----------------------------- MODULE StatusPush -----------------------------
\* The status push and the aircraft revision a unit tells its phones, as the code runs it:
\*   products/common/services/config_link.cpp    ConfigLinkService::tick pass order:
\*       set_* (each pushes when its field changed and the link is up), resume_replies,
\*       the rx loop while not replying, ConfigService::tick (push when due or revised)
\*   products/common/services/config_reports.cpp  push_status, send_status, format_status
\*   products/common/services/config_service.cpp  send_config (told_revision_), status_push_due_
\*   core/comms/config.cpp                        broadcast, deliver, hold, resume
\*   hardware/platform/zephyr/link.cpp            Link::send (every connection, the smallest
\*       payload decides, Ok when one phone took it), send_to, notify_one (4 in flight)
\*   server/app/javascript/skyblip/update.js      #learn, #statused, #configured
\* Phone A is a config page. Phone B is a second page or an EFB on a 20-byte link that never
\* subscribes to config. The Bluetooth thread completes notifications in order, one at a time.
EXTENDS Naturals, Sequences

CONSTANTS MaxChanges, MaxRevisions, MaxCommands, Cap, BKind, MaxConnects,
          DeferWhileHeld, PerPhone

P == {"A", "B"}
Kind(x) == IF x = "A" THEN "page" ELSE BKind
Page(x) == Kind(x) = "page"

VARIABLES
  ctx, big, rev,                 \* what the unit's state says now (context_.state, the store)
  s, due, told,                  \* ConfigService: last status it was set to, push owed, told_revision_
  cid, conns, sub, air,          \* Bluetooth: connection id (0 down), connects, config subscription, in-flight frames
  claim, held, rxq, commands,    \* ConfigChannel claim, the one held frame, frames from phones
  seen, listed, asked,           \* each page: last status it read, the revision it listed, get asked
  pc

vars == <<ctx, big, rev, s, due, told, cid, conns, sub, air, claim, held, rxq, commands,
          seen, listed, asked, pc>>

NoFrame == [k |-> "none", to |-> "none", c |-> 0, v |-> 0, r |-> 0, big |-> FALSE]
NoClaim == [p |-> "none", c |-> 0]

Init ==
  /\ ctx = 1 /\ big = FALSE /\ rev = 1
  /\ s = 1 /\ due = FALSE /\ told = 0
  /\ cid = [x \in P |-> 0] /\ conns = 0 /\ sub = [x \in P |-> FALSE]
  /\ air = [x \in P |-> <<>>]
  /\ claim = NoClaim /\ held = NoFrame /\ rxq = <<>> /\ commands = 0
  /\ seen = [x \in P |-> 0] /\ listed = [x \in P |-> 0] /\ asked = [x \in P |-> FALSE]
  /\ pc = "set"

live == [x \in P |-> cid[x] /= 0]
LinkUp == \E x \in P : live[x]
Narrow(x) == Kind(x) = "efb"
Fits(x, f) == ~(f.big /\ Narrow(x))
\* Link::payload_bytes(): the smallest payload of every live connection
FitsAll(f) == \A x \in P : live[x] => Fits(x, f)
Room(x) == Len(air[x]) < Cap

\* notify_one for the config endpoint
Notify(x) == IF ~sub[x] THEN "Unsubscribed" ELSE IF ~Room(x) THEN "WouldBlock" ELSE "Ok"

Replying == held /= NoFrame
AircraftChanged == told /= 0 /\ rev /= told
StatusFrame(r) == [k |-> "status", to |-> "all", v |-> s, r |-> r, big |-> big \/ r /= 0]

\* ------------------------------------------------------------ the unit's push
\* push_status: broadcast; due when it would block; told_revision_ moves unless due
Push(v) ==
  LET r == IF AircraftChanged THEN rev ELSE 0
      f == [k |-> "status", to |-> "all", c |-> 0, v |-> v, r |-> r, big |-> big \/ r /= 0]
      fits(x) == PerPhone => Fits(x, f)
      took == {x \in P : live[x] /\ fits(x) /\ Notify(x) = "Ok"}
      blocks == {x \in P : live[x] /\ fits(x) /\ Notify(x) = "WouldBlock"}
      owes == IF PerPhone THEN blocks /= {} ELSE took = {} /\ blocks /= {}
  IN IF DeferWhileHeld /\ Replying THEN /\ due' = TRUE /\ UNCHANGED <<air, told>>
     ELSE IF ~PerPhone /\ ~FitsAll(f) THEN
       \* Link::send refuses the frame for every phone: OutOfRange, counted as a drop
       /\ due' = FALSE /\ air' = air /\ told' = IF r /= 0 THEN r ELSE told
     ELSE
       /\ air' = [x \in P |-> IF x \in took THEN Append(air[x], f) ELSE air[x]]
       /\ due' = owes
       /\ told' = IF r /= 0 /\ ~owes THEN r ELSE told

\* ------------------------------------------------------------ Bluetooth and the world
Connect(x) ==
  /\ ~live[x] /\ conns < MaxConnects
  /\ cid' = [cid EXCEPT ![x] = conns + 1] /\ conns' = conns + 1
  /\ UNCHANGED <<ctx, big, rev, s, due, told, sub, air, claim, held, rxq, commands, seen,
                 listed, asked, pc>>

\* a page subscribes, then #learn writes status and get
Subscribe(x) ==
  /\ live[x] /\ Page(x) /\ ~sub[x] /\ commands + 2 <= MaxCommands
  /\ sub' = [sub EXCEPT ![x] = TRUE]
  /\ rxq' = rxq \o <<[p |-> x, c |-> cid[x], cmd |-> "status"], [p |-> x, c |-> cid[x], cmd |-> "get"]>>
  /\ commands' = commands + 2
  /\ UNCHANGED <<ctx, big, rev, s, due, told, cid, conns, air, claim, held, seen, listed,
                 asked, pc>>

Drop(x) ==
  /\ live[x]
  /\ cid' = [cid EXCEPT ![x] = 0] /\ sub' = [sub EXCEPT ![x] = FALSE]
  /\ air' = [air EXCEPT ![x] = <<>>]
  /\ seen' = [seen EXCEPT ![x] = 0] /\ listed' = [listed EXCEPT ![x] = 0]
  /\ asked' = [asked EXCEPT ![x] = FALSE]
  /\ UNCHANGED <<ctx, big, rev, s, due, told, conns, claim, held, rxq, commands, pc>>

\* the page reads the oldest frame in flight
Complete(x) ==
  /\ air[x] /= <<>>
  /\ LET f == Head(air[x]) IN
     /\ air' = [air EXCEPT ![x] = Tail(air[x])]
     /\ IF f.k = "status" THEN
          /\ seen' = [seen EXCEPT ![x] = f.v]
          \* #statused: a listed page whose revision moved reads the config again
          /\ IF f.r /= 0 /\ listed[x] /= 0 /\ f.r /= listed[x] /\ ~asked[x]
             THEN /\ rxq' = Append(rxq, [p |-> x, c |-> cid[x], cmd |-> "get"])
                  /\ asked' = [asked EXCEPT ![x] = TRUE]
             ELSE UNCHANGED <<rxq, asked>>
          /\ UNCHANGED <<listed, commands>>
        ELSE
          /\ listed' = [listed EXCEPT ![x] = f.r] /\ asked' = [asked EXCEPT ![x] = FALSE]
          /\ UNCHANGED <<seen, rxq, commands>>
  /\ UNCHANGED <<ctx, big, rev, s, due, told, cid, conns, sub, claim, held, pc>>

\* a status field changes, and whether the frame outgrows 20 bytes (screen test, own transponder)
Change ==
  /\ ctx < MaxChanges
  /\ ctx' = ctx + 1 /\ big' \in BOOLEAN
  /\ UNCHANGED <<rev, s, due, told, cid, conns, sub, air, claim, held, rxq, commands, seen,
                 listed, asked, pc>>

\* USE on the glass picks another aircraft
Revise ==
  /\ rev < MaxRevisions
  /\ rev' = rev + 1
  /\ UNCHANGED <<ctx, big, s, due, told, cid, conns, sub, air, claim, held, rxq, commands,
                 seen, listed, asked, pc>>

\* ------------------------------------------------------------ the main loop's pass
\* drain_link_events' release_departed_holder, then set_*: push when a field changed
SetStep ==
  /\ pc = "set"
  /\ claim' = IF claim /= NoClaim /\ cid[claim.p] /= claim.c THEN NoClaim ELSE claim
  /\ IF ctx /= s THEN
       /\ s' = ctx
       /\ IF LinkUp THEN Push(ctx) ELSE UNCHANGED <<due, told, air>>
     ELSE UNCHANGED <<s, due, told, air>>
  /\ pc' = "resume"
  /\ UNCHANGED <<ctx, big, rev, cid, conns, sub, held, rxq, commands, seen, listed, asked>>

\* resume(): send the held frame again; it waits while it would block (the 2 s ceiling aside)
Resume ==
  /\ pc = "resume"
  /\ IF held /= NoFrame THEN
       IF cid[held.to] /= held.c THEN /\ held' = NoFrame /\ UNCHANGED air
       ELSE IF Room(held.to) THEN
         /\ air' = [air EXCEPT ![held.to] = Append(air[held.to], held)] /\ held' = NoFrame
       ELSE UNCHANGED <<held, air>>
     ELSE UNCHANGED <<held, air>>
  /\ pc' = "rx"
  /\ UNCHANGED <<ctx, big, rev, s, due, told, cid, conns, sub, claim, rxq, commands, seen,
                 listed, asked>>

\* deliver(): a reply to the holder goes now, or waits in the held slot
Reply(x, f) ==
  IF Room(x) THEN /\ air' = [air EXCEPT ![x] = Append(air[x], f)] /\ UNCHANGED held
  ELSE /\ held' = f /\ UNCHANGED air

RxOne ==
  /\ pc = "rx" /\ ~Replying /\ rxq /= <<>>
  /\ LET m == Head(rxq) IN
     /\ IF cid[m.p] /= m.c THEN UNCHANGED <<claim, air, held, told>>
        ELSE IF claim /= NoClaim /\ claim /= [p |-> m.p, c |-> m.c] THEN
          \* refuse_unclaimed: an acknowledgement, not modeled as a frame the page reads
          UNCHANGED <<claim, air, held, told>>
        ELSE
          /\ claim' = [p |-> m.p, c |-> m.c]
          /\ IF m.cmd = "status" THEN
               /\ Reply(m.p, [k |-> "status", to |-> m.p, c |-> m.c, v |-> s, r |-> 0, big |-> big])
               /\ UNCHANGED told
             ELSE
               /\ Reply(m.p, [k |-> "config", to |-> m.p, c |-> m.c, v |-> 0, r |-> rev, big |-> TRUE])
               /\ told' = rev
  /\ rxq' = Tail(rxq)
  /\ UNCHANGED <<ctx, big, rev, s, due, cid, conns, sub, commands, seen, listed, asked, pc>>

RxDone ==
  /\ pc = "rx" /\ (Replying \/ rxq = <<>>)
  /\ pc' = "tick"
  /\ UNCHANGED <<ctx, big, rev, s, due, told, cid, conns, sub, air, claim, held, rxq,
                 commands, seen, listed, asked>>

\* ConfigService::tick: push when owed or the aircraft revision moved
Tick ==
  /\ pc = "tick"
  /\ IF (due \/ AircraftChanged) /\ LinkUp THEN Push(s)
     ELSE UNCHANGED <<due, told, air>>
  /\ pc' = "set"
  /\ UNCHANGED <<ctx, big, rev, s, cid, conns, sub, claim, held, rxq, commands, seen, listed, asked>>

Env == Change \/ Revise \/ \E x \in P : Connect(x) \/ Subscribe(x) \/ Drop(x) \/ Complete(x)
Pass == SetStep \/ Resume \/ RxOne \/ RxDone \/ Tick
Next == Env \/ Pass

Spec == Init /\ [][Next]_vars

\* ------------------------------------------------------------ properties
\* nothing left to happen: every frame read, nothing held, queued or owed, the pass caught up
Quiet == /\ \A x \in P : air[x] = <<>>
         /\ held = NoFrame /\ rxq = <<>> /\ ~due /\ ctx = s /\ ~AircraftChanged
         /\ pc = "set"

\* a page that read a status reads the unit's status once all is quiet
StatusCurrent == Quiet => \A x \in P : (live[x] /\ seen[x] /= 0) => seen[x] = s

\* a page that listed the aircraft lists the unit's revision once all is quiet
RevisionCurrent == Quiet => \A x \in P : (live[x] /\ listed[x] /= 0) => listed[x] = rev
=============================================================================

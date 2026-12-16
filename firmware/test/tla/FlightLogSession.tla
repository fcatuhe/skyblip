--------------------------- MODULE FlightLogSession ---------------------------
(* FlightLogService::tick (products/common/services/flight_log.cpp) with
   flight::LogSession (core/flight/log_session.cpp), flight::LogEvents (log_events.cpp)
   and the session side of RecordStore (begin_session, end_session, claim_sector,
   base_session, step_erase's end). A pass reads the pilot's flight and fix, which can
   change between any two passes. The pilot's erase lands between passes (shell.h
   take_confirmed). A reboot clears RAM. Every append may be deferred by the flash window.
   Each held fix and each event carries the session it was taken for; the flash keeps
   the session id each record was filed under. Session ids are 1, 2, ...; 0 is none. *)
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS RingCap, Backlog, MaxSessions, MaxPasses, MaxErases, MaxBoots, EraseOnlyClosed,
          FixedErase  \* the erase's end drops the events taken for the sessions it erased

VARIABLES
    open, closing, toFlush, ring,          \* LogSession: ring holds the session tag of each fix
    sid,                                   \* LogSession::session_id_
    evOpen, backlog, ending, active,       \* LogEvents: backlog of tags, ending/active tracks' tag (0 none)
    claimed, claimedSession, storeSession, \* RecordStore
    erasing,
    filed,                                 \* set of <<kind, tag, filedUnder>>
    nextId, passes, erases, boots

vars == <<open, closing, toFlush, ring, sid, evOpen, backlog, ending, active, claimed,
          claimedSession, storeSession, erasing, filed, nextId, passes, erases, boots>>

Base == IF claimed THEN claimedSession ELSE storeSession

Init == /\ open = FALSE /\ closing = FALSE /\ toFlush = 0 /\ ring = <<>> /\ sid = 0
        /\ evOpen = FALSE /\ backlog = <<>> /\ ending = 0 /\ active = 0
        /\ claimed = FALSE /\ claimedSession = 0 /\ storeSession = 0
        /\ erasing = FALSE /\ filed = {} /\ nextId = 1
        /\ passes = 0 /\ erases = 0 /\ boots = 0

Push(q, x, cap) == IF Len(q) = cap THEN Append(Tail(q), x) ELSE Append(q, x)

(* the pilot confirms "erase logs" on the glass *)
Erase == /\ ~erasing /\ erases < MaxErases
         /\ EraseOnlyClosed => (~open /\ ~closing)
         /\ erasing' = TRUE /\ erases' = erases + 1
         /\ UNCHANGED <<open, closing, toFlush, ring, sid, evOpen, backlog, ending, active,
                        claimed, claimedSession, storeSession, filed, nextId, passes, boots>>

(* power cut and boot: RecordStore::recover, a fresh LogSession and LogEvents *)
Boot == /\ boots < MaxBoots
        /\ boots' = boots + 1
        /\ open' = FALSE /\ closing' = FALSE /\ toFlush' = 0 /\ ring' = <<>> /\ sid' = 0
        /\ evOpen' = FALSE /\ backlog' = <<>> /\ ending' = 0 /\ active' = 0
        /\ claimed' = FALSE /\ claimedSession' = 0 /\ storeSession' = 0 /\ erasing' = FALSE
        /\ UNCHANGED <<filed, nextId, passes, erases>>

(* step_erase's last pass, then session_.reset() *)
EraseEnds == /\ erasing /\ passes < MaxPasses
             /\ passes' = passes + 1
             /\ erasing' = FALSE
             /\ filed' = {}
             /\ claimed' = FALSE /\ storeSession' = 0
             /\ open' = FALSE /\ closing' = FALSE /\ toFlush' = 0 /\ ring' = <<>> /\ sid' = 0
             /\ IF FixedErase
                THEN /\ evOpen' = FALSE /\ backlog' = <<>> /\ ending' = 0 /\ active' = 0
                ELSE UNCHANGED <<evOpen, backlog, ending, active>>
             /\ UNCHANGED <<claimedSession, nextId, erases, boots>>

(* LogSession::update; returns the action, the new session state *)
Update(flying, usable, due) ==
    IF open /\ ~flying
    THEN [act |-> "close",
          ring |-> IF usable THEN Push(ring, sid, RingCap) ELSE ring,
          open |-> FALSE, closing |-> TRUE,
          toFlush |-> Len(IF usable THEN Push(ring, sid, RingCap) ELSE ring),
          sid |-> sid, nextId |-> nextId]
    ELSE IF ~usable \/ ~due \/ closing
    THEN [act |-> "idle", ring |-> ring, open |-> open, closing |-> closing,
          toFlush |-> toFlush, sid |-> sid, nextId |-> nextId]
    ELSE IF ~flying /\ ~open
    THEN [act |-> "idle", ring |-> Push(ring, 0, RingCap), open |-> FALSE,
          closing |-> closing, toFlush |-> toFlush, sid |-> sid, nextId |-> nextId]
    ELSE IF ~open
    THEN \* session_id_ = ring_[head_].utc_s: the held pre-takeoff fixes join it
         [act |-> "open",
          ring |-> [i \in 1..Len(Push(ring, 0, RingCap)) |-> nextId],
          open |-> TRUE, closing |-> FALSE, toFlush |-> toFlush, sid |-> nextId,
          nextId |-> nextId + 1]
    ELSE [act |-> "append", ring |-> Push(ring, sid, RingCap), open |-> TRUE,
          closing |-> closing, toFlush |-> toFlush, sid |-> sid, nextId |-> nextId]

(* one pass with the erase over: update, open/close, watch, drain.
   The drain is unrolled: d = number of appends the flash window lets through,
   claimNow = whether the first append needs a sector. *)
Pass == /\ ~erasing /\ passes < MaxPasses
        /\ passes' = passes + 1
        /\ \E flying, usable, due \in BOOLEAN :
             LET u == Update(flying, usable, due)
                 newSession == u.act = "open"
                 st0 == IF newSession THEN u.sid ELSE storeSession
                 cl0 == IF newSession THEN FALSE ELSE claimed
                 eo0 == IF newSession THEN TRUE ELSE IF u.act = "close" THEN FALSE ELSE evOpen
                 bl0 == IF newSession THEN <<>> ELSE backlog
                 act0 == IF newSession THEN 0 ELSE active
                 en0 == IF newSession THEN 0
                        ELSE IF u.act = "close" /\ active # 0 THEN active ELSE ending
                 act1 == IF u.act = "close" THEN 0 ELSE act0
                 watching == u.act \in {"open", "append"} /\ eo0
                 owed == IF u.open THEN Len(u.ring) ELSE u.toFlush
             IN /\ u.nextId <= MaxSessions + 1
                /\ \E pushStatus \in (IF watching THEN BOOLEAN ELSE {FALSE}),
                      endTrack \in (IF watching THEN BOOLEAN ELSE {FALSE}) :
                     LET bl1 == IF watching /\ pushStatus THEN Push(bl0, u.sid, Backlog) ELSE bl0
                         bl2 == IF watching /\ endTrack /\ act1 # 0 THEN Push(bl1, act1, Backlog) ELSE bl1
                         act2 == IF watching THEN (IF endTrack THEN 0 ELSE u.sid) ELSE act1
                         evq == bl2 \o (IF en0 # 0 THEN <<en0>> ELSE <<>>)
                         maxD == IF Len(evq) + owed < 4 THEN Len(evq) + owed ELSE 4
                     IN \E d \in 0..maxD :
                          LET nev == IF d < Len(evq) THEN d ELSE Len(evq)
                              eventsDone == nev = Len(evq)
                              left == d - nev
                              nfix == IF ~eventsDone THEN 0 ELSE IF left < owed THEN left ELSE owed
                              n == nev + nfix
                              base == IF cl0 THEN claimedSession ELSE st0
                              items == [i \in 1..n |->
                                          IF i <= nev THEN <<"event", evq[i], base>>
                                          ELSE <<"fix", u.ring[i - nev], base>>]
                              ring1 == SubSeq(u.ring, nfix + 1, Len(u.ring))
                              tf1 == IF u.open THEN u.toFlush ELSE u.toFlush - nfix
                          IN /\ open' = u.open
                             /\ ring' = ring1
                             /\ toFlush' = tf1
                             /\ closing' = (u.closing /\ ~(eventsDone /\ tf1 = 0))
                             /\ sid' = u.sid
                             /\ nextId' = u.nextId
                             /\ storeSession' = st0
                             /\ claimed' = (cl0 \/ n > 0)
                             /\ claimedSession' = IF ~cl0 /\ n > 0 THEN st0 ELSE claimedSession
                             /\ evOpen' = eo0
                             /\ backlog' = IF nev >= Len(bl2) THEN <<>> ELSE SubSeq(bl2, nev + 1, Len(bl2))
                             /\ ending' = IF en0 # 0 /\ nev = Len(evq) THEN 0 ELSE en0
                             /\ active' = act2
                             /\ filed' = filed \cup {items[i] : i \in 1..n}
        /\ UNCHANGED <<erasing, erases, boots>>

Next == Erase \/ EraseEnds \/ Boot \/ Pass

Spec == Init /\ [][Next]_vars

(* every record is filed under the session it was taken for *)
FiledUnderOwnSession == \A r \in filed: r[3] = r[2]

(* no record is filed under no session *)
NoSessionZero == \A r \in filed: r[3] # 0

=============================================================================

---------------------------- MODULE UnitReporting ----------------------------
\* The server's picture of one unit, built from journal events heard in any
\* order: Unit::Reporting#read, Unit#record_firmware, Unit::Firmware#continue,
\* report_channel (device.channel_chosen), attest_firmware (attestation,
\* heard at once), report_install. Every action ticks the clock, so the
\* server's Time.current at a hearing is later than the event it hears.
EXTENDS Naturals, FiniteSets, Sequences

CONSTANTS MaxT, Activated, TagNil, Channels, Versions, Tracks, NoVal, Browsers, Fixed

VARIABLES now, truth, pending, heard, unit, rows, installFrom, linked

vars == <<now, truth, pending, heard, unit, rows, installFrom, linked>>

Max(a, b) == IF a >= b THEN a ELSE b

Init ==
  /\ now = 0
  /\ truth = [ch |-> CHOOSE c \in Channels : TRUE,
              ver |-> CHOOSE v \in Versions : TRUE,
              trk |-> CHOOSE t \in Tracks : TRUE]
  /\ pending = [b \in Browsers |-> <<>>]
  /\ linked = {}
  /\ heard = {}
  \* exists, activated, updatedAt, channel, tagNil
  /\ unit = IF Activated
             THEN [exists |-> TRUE, updatedAt |-> 0, channel |-> NoVal, channelAt |-> NoVal, tagNil |-> TagNil]
             ELSE [exists |-> FALSE, updatedAt |-> 0, channel |-> NoVal, channelAt |-> NoVal, tagNil |-> FALSE]
  /\ rows = <<>>
  /\ installFrom = NoVal

Tick == now' = now + 1

\* ---------------------------------------------------------------- the world
\* A browser connects and reads the unit: device.read, then device.installed
\* when it comes back from an install it started.
Connect(b) ==
  /\ now < MaxT
  /\ Tick
  /\ LET r == [k |-> "read", at |-> now + 1, ch |-> truth.ch, ver |-> truth.ver, trk |-> truth.trk]
         i == [k |-> "installed", at |-> now + 1, ch |-> NoVal, ver |-> truth.ver, trk |-> NoVal]
     IN pending' = [pending EXCEPT ![b] = @ \o <<r>> \o (IF installFrom # NoVal THEN <<i>> ELSE <<>>)]
  /\ installFrom' = NoVal
  /\ linked' = linked \cup {b}
  /\ UNCHANGED <<truth, heard, unit, rows>>

\* The pilot picks a channel on the channel page: the unit holds it at once.
Choose(b, c) ==
  /\ now < MaxT
  /\ b \in linked
  /\ c # truth.ch
  /\ Tick
  /\ truth' = [truth EXCEPT !.ch = c]
  /\ pending' = [pending EXCEPT ![b] = Append(@, [k |-> "chosen", at |-> now + 1, ch |-> c, ver |-> NoVal, trk |-> NoVal])]
  /\ UNCHANGED <<heard, unit, rows, installFrom, linked>>

Install(v, t) ==
  /\ now < MaxT
  /\ v # truth.ver
  /\ Tick
  /\ truth' = [truth EXCEPT !.ver = v, !.trk = t]
  /\ installFrom' = truth.ver
  /\ linked' = {}
  /\ UNCHANGED <<pending, heard, unit, rows>>

\* --------------------------------------------------------------- the server
Latest ==
  IF rows = <<>> THEN 0
  ELSE CHOOSE i \in 1..Len(rows) :
         \A j \in 1..Len(rows) : j # i =>
           \/ rows[i].createdAt > rows[j].createdAt
           \/ (rows[i].createdAt = rows[j].createdAt /\ i > j)

Rank(s) == CASE s = "read" -> 0 [] s = "installed" -> 1 [] s = "attested" -> 2

Precedes(row, at) == row.createdAt <= at /\ (row.readAt = NoVal \/ row.readAt <= at)

\* Unit#record_firmware and Unit::Firmware#continue, release and variant equal.
RecordFirmware(rs, ver, source, at, trk) ==
  LET l == IF rs = <<>> THEN 0
           ELSE CHOOSE i \in 1..Len(rs) :
                  \A j \in 1..Len(rs) : j # i =>
                    \/ rs[i].createdAt > rs[j].createdAt
                    \/ (rs[i].createdAt = rs[j].createdAt /\ i > j)
  IN IF l # 0 /\ rs[l].ver = ver
     THEN [rs EXCEPT ![l] =
             [@ EXCEPT !.source = IF Rank(source) > Rank(@) THEN source ELSE @,
                       !.trk = IF source = "read" /\ (rs[l].readAt = NoVal \/ rs[l].readAt <= at) /\ trk # NoVal
                               THEN trk ELSE @,
                       !.readAt = IF source = "read" /\ (rs[l].readAt = NoVal \/ rs[l].readAt <= at)
                                  THEN at ELSE @]]
     ELSE IF source # "read" \/ l = 0 \/ Precedes(rs[l], at)
     THEN Append(rs, [ver |-> ver, source |-> source, createdAt |-> at,
                      readAt |-> IF source = "read" THEN at ELSE NoVal,
                      trk |-> IF source = "read" THEN trk ELSE NoVal, installed |-> FALSE])
     ELSE rs

\* The fix: the channel keeps the time it was stated, as the pairing does.
RecordChannel(u, e) ==
  IF e.ch # NoVal /\ (u.channelAt = NoVal \/ e.at >= u.channelAt)
  THEN [u EXCEPT !.channel = e.ch, !.channelAt = e.at]
  ELSE u

\* Unit::Reporting#read, heard at Time.current = now + 1.
HearRead(e) ==
  LET t == now + 1
      u1 == IF ~unit.exists
            THEN [unit EXCEPT !.exists = TRUE, !.updatedAt = e.at]
            ELSE IF ~Activated /\ e.at >= unit.updatedAt
            THEN [unit EXCEPT !.updatedAt = e.at]
            ELSE IF e.at > unit.updatedAt
            THEN [unit EXCEPT !.updatedAt = e.at]
            ELSE unit
      u2 == IF u1.tagNil THEN [u1 EXCEPT !.tagNil = FALSE, !.updatedAt = t] ELSE u1
      u3 == IF Fixed
            THEN RecordChannel(u2, e)
            ELSE IF e.ch # NoVal /\ e.at >= u2.updatedAt /\ e.ch # u2.channel
            THEN [u2 EXCEPT !.channel = e.ch, !.updatedAt = t]
            ELSE u2
  IN /\ unit' = u3
     /\ rows' = RecordFirmware(rows, e.ver, "read", e.at, e.trk)

\* report_channel: update! with no time check.
HearChosen(e) ==
  /\ unit.exists
  /\ unit' = IF Fixed THEN RecordChannel(unit, e)
             ELSE IF e.ch # unit.channel THEN [unit EXCEPT !.channel = e.ch, !.updatedAt = now + 1] ELSE unit
  /\ UNCHANGED rows

\* report_install
HearInstalled(e) ==
  /\ UNCHANGED unit
  /\ LET l == Latest
     IN rows' = IF l # 0 /\ rows[l].ver = e.ver /\ e.at >= rows[l].createdAt
                THEN [rows EXCEPT ![l] = [@ EXCEPT !.source = IF Rank("installed") > Rank(@) THEN "installed" ELSE @,
                                                   !.installed = TRUE]]
                ELSE rows

Hear(b) ==
  /\ now < MaxT
  /\ pending[b] # <<>>
  /\ Tick
  /\ pending' = [pending EXCEPT ![b] = Tail(@)]
  /\ LET e == Head(pending[b]) IN
       /\ heard' = heard \cup {e}
       /\ CASE e.k = "read" -> HearRead(e)
            [] e.k = "chosen" -> IF unit.exists THEN HearChosen(e) ELSE UNCHANGED <<unit, rows>>
            [] e.k = "installed" -> HearInstalled(e)
  /\ UNCHANGED <<truth, installFrom, linked>>

\* FirmwareAttestation: an activated unit signs its running version, and the
\* server records it in the same request, at Time.current.
Attest ==
  /\ Activated
  /\ linked # {}
  /\ now < MaxT
  /\ Tick
  /\ LET e == [k |-> "attested", at |-> now + 1, ch |-> NoVal, ver |-> truth.ver, trk |-> NoVal]
     IN /\ heard' = heard \cup {e}
        /\ unit' = [unit EXCEPT !.updatedAt = now + 1]
        /\ rows' = RecordFirmware(rows, truth.ver, "attested", now + 1, NoVal)
  /\ UNCHANGED <<truth, pending, installFrom, linked>>

Next ==
  \/ \E b \in Browsers : Connect(b)
  \/ \E b \in Browsers, c \in Channels : Choose(b, c)
  \/ \E v \in Versions, t \in Tracks : Install(v, t)
  \/ \E b \in Browsers : Hear(b)
  \/ Attest

Spec == Init /\ [][Next]_vars

\* ------------------------------------------------------------- properties
Settled == (\A b \in Browsers : pending[b] = <<>>) /\ unit.exists

Newest(S) == CHOOSE e \in S : \A f \in S : f.at <= e.at

ChannelEvents == {e \in heard : e.ch # NoVal}
VersionEvents == {e \in heard : e.k \in {"read", "attested"}}
Reads == {e \in heard : e.k = "read"}

\* Once every event is heard, the unit's channel is the one the newest event stated.
ChannelNewest ==
  Settled /\ ChannelEvents # {} => unit.channel = Newest(ChannelEvents).ch

\* Once every event is heard, the latest stretch runs the version the newest event stated.
FirmwareNewest ==
  Settled /\ VersionEvents # {} => rows # <<>> /\ rows[Latest].ver = Newest(VersionEvents).ver

\* The latest stretch names the track of the newest read on its version.
TrackNewest ==
  (Settled /\ rows # <<>> /\ (\E e \in Reads : e.ver = rows[Latest].ver)) =>
    rows[Latest].trk = Newest({e \in Reads : e.ver = rows[Latest].ver}).trk

\* The unit was last seen at the newest event that names it.
LastSeenNewest ==
  Settled /\ ~Activated /\ Reads # {} => unit.updatedAt = Newest(Reads).at

TypeOK == now \in 0..MaxT
=============================================================================

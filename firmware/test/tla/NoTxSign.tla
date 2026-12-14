------------------------------ MODULE NoTxSign ------------------------------
(* The NO TX shake in flight: AlarmService::tick (products/common/services/alarm.cpp)
   reads TransmitGate::shown() and the confirmed flight state, begins
   indication::kSignNoTx once as NO TX appears in flight
   (stopped_transmitting_in_flight, no_tx_in_flight_), then cancels any sign while
   annunciation::Policy's voice is Traffic. The Policy keeps Voice::Traffic for as
   long as a target is announced: it plays the advisory's two calls, then stands
   silent (test_annunciation: the target standing says nothing more).
   One step is one pass of the loop. A sign that survives its pass is felt. *)
EXTENDS Integers, TLC

CONSTANTS Fixed

VARIABLES shown, airborne, voice, noTxInFlight, owed, sign, felt, passes

vars == <<shown, airborne, voice, noTxInFlight, owed, sign, felt, passes>>

Voices == {"none", "calling", "standing"}

Init ==
    /\ shown = FALSE /\ airborne = TRUE /\ voice = "none"
    /\ noTxInFlight = FALSE /\ owed = FALSE /\ sign = "none" /\ felt = FALSE /\ passes = 0

\* the Policy: a call starts when a target is announced, stands silent once its tune
\* is played, and is released when nothing is announced
VoiceNext(v) ==
    CASE voice = "none" -> v \in {"none", "calling"}
      [] voice = "calling" -> v \in Voices
      [] voice = "standing" -> v \in Voices

Pass ==
    \E s \in BOOLEAN, a \in BOOLEAN, v \in Voices :
        /\ VoiceNext(v) /\ passes < 8
        /\ shown' = s /\ airborne' = a /\ voice' = v /\ passes' = passes + 1
        /\ LET inFlight == s /\ a
               appeared == inFlight /\ ~noTxInFlight
           IN IF ~Fixed THEN
                \* as is: begin on the pass NO TX appears, cancel under any Traffic voice
                LET begun == IF appeared THEN "notx" ELSE sign
                    kept == IF v # "none" THEN "none" ELSE begun
                IN /\ noTxInFlight' = inFlight
                   /\ owed' = FALSE
                   /\ felt' = IF appeared THEN (kept = "notx") ELSE (felt \/ kept = "notx")
                   /\ sign' = "none"
              ELSE
                \* fixed: only a call in progress outranks the shake, which stays owed
                \* until it plays, for as long as NO TX stands in flight
                LET calling == v = "calling"
                    cut == calling /\ sign = "notx"
                    due == inFlight /\ (appeared \/ owed \/ cut)
                    begun == IF due /\ ~calling THEN "notx" ELSE IF calling THEN "none" ELSE sign
                IN /\ noTxInFlight' = inFlight
                   /\ owed' = (due /\ calling)
                   /\ felt' = IF appeared THEN (begun = "notx") ELSE (felt \/ begun = "notx")
                   /\ sign' = "none"

Spec == Init /\ [][Pass]_vars

\* docs/behavior/pages.md: in flight the Go shakes once as NO TX appears. Whenever NO TX
\* stands in flight and no call holds the shake back, it has been felt.
NoTxFelt == (shown /\ airborne /\ ~owed /\ voice # "calling") => felt

=============================================================================

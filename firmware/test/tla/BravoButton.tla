---------------------------- MODULE BravoButton ----------------------------
\* Bravo's one button between the lamp's three askers, as the code runs it:
\*   products/skyblip_bravo/services/button.cpp  (sync_prompt, sync_pairing, contacts, press, arm)
\*   products/common/prompt_answer.h             (ask, contact, arm_once_quiet, press, disarm)
\*   core/indication/lamp.cpp condition_for       (Alarm > Prompt > Pairing)
\*   products/skyblip_bravo/pairing.cpp           (request_, answer -> offer_)
\*   products/common/services/config_prompt.cpp  (pending_, prompts_staged_, confirm)
\* Bravo's pass: config, ..., alarm (lamp), button, ..., peer. The phone, the Gos, the alarm
\* grader and the thumb act between passes. A pass is one atomic step.
\* Time: "recent" flags say the 1 s settle has not passed; Wait ages them all.
EXTENDS Naturals, Sequences

CONSTANTS FixPrompt, FixRequester, MaxEvents

Gos == {"G1", "G2"}
None == "none"

VARIABLES
  pending, gen,               \* ConfigService: the phone's prompt and prompts_staged_
  alarm,                      \* alarm_undismissed >= Advisory
  request, pairingStanding,   \* Pairing::request_ and state.link.pairing_standing (peer tick)
  lamp,                       \* the condition the alarm service computed this pass
  promptSeen, genSeen,        \* ButtonService prompt_, prompts_staged_
  requestedSeen, reqSeen,     \* ButtonService requested_ (and, with FixRequester, the requester)
  aArmed, aRecent, aFor,      \* answer_: armed, asked within the settle, the prompt it armed for
  pArmed, pRecent, pFor,      \* pairing_: armed, asked within the settle, the Go it armed for
  pressing, releasedRecent,   \* the shared contact state both PromptAnswers keep
  inq, events, thumb,         \* contact events queued for the button tick, and the thumb
  lampAtDown,                 \* what the lamp showed when the thumb went down
  shown, shownOld, downOld, downShown, \* the lamp's asker (condition, prompt, Go), and whether a second passed on it
  wrongAccept, wrongAnswer, alarmUnheard

vars == <<pending, gen, alarm, request, pairingStanding, lamp, promptSeen, genSeen,
          requestedSeen, reqSeen, aArmed, aRecent, aFor, pArmed, pRecent, pFor, pressing,
          releasedRecent, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown, wrongAccept, wrongAnswer, alarmUnheard>>

Init ==
  /\ pending = FALSE /\ gen = 0 /\ alarm = FALSE
  /\ request = None /\ pairingStanding = FALSE /\ lamp = "other"
  /\ promptSeen = FALSE /\ genSeen = 0 /\ requestedSeen = FALSE /\ reqSeen = None
  /\ aArmed = FALSE /\ aRecent = FALSE /\ aFor = 0
  /\ pArmed = FALSE /\ pRecent = FALSE /\ pFor = None
  /\ pressing = FALSE /\ releasedRecent = FALSE
  /\ inq = <<>> /\ events = 0 /\ thumb = "up" /\ lampAtDown = "other"
  /\ shown = [c |-> "other", g |-> 0, r |-> None] /\ shownOld = FALSE /\ downOld = FALSE
  /\ downShown = [c |-> "other", g |-> 0, r |-> None]
  /\ wrongAccept = FALSE /\ wrongAnswer = FALSE /\ alarmUnheard = FALSE

Env == <<lamp, promptSeen, genSeen, requestedSeen, reqSeen, aArmed, aRecent, aFor, pArmed,
         pRecent, pFor, pressing, releasedRecent, wrongAccept, wrongAnswer, alarmUnheard>>

\* ------------------------------------------------------------ the world, between passes
Stage ==          \* a phone's set, power off, capture... stages a prompt
  /\ ~pending /\ pending' = TRUE /\ gen' = 1 - gen
  /\ UNCHANGED <<alarm, request, pairingStanding, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
Unstage ==        \* the prompt expires, or its phone leaves
  /\ pending /\ pending' = FALSE
  /\ UNCHANGED <<gen, alarm, request, pairingStanding, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
AlarmOn ==
  /\ ~alarm /\ alarm' = TRUE
  /\ UNCHANGED <<pending, gen, request, pairingStanding, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
AlarmOff ==       \* the threat goes
  /\ alarm /\ alarm' = FALSE
  /\ UNCHANGED <<pending, gen, request, pairingStanding, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
\* PeerService::tick runs last in the pass: forget_gone withdraws, a claim asks, and
\* Pairing::hear expires a request and lets the next Go ask, all inside one tick.
SetRequest(r) ==
  /\ request /= r /\ request' = r /\ pairingStanding' = (r /= None)
  /\ UNCHANGED <<pending, gen, alarm, inq, events, thumb, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
Down ==
  /\ thumb = "up" /\ events < MaxEvents
  /\ thumb' = "down" /\ inq' = Append(inq, "down") /\ events' = events + 1 /\ lampAtDown' = lamp
  /\ downOld' = shownOld /\ downShown' = shown
  /\ UNCHANGED <<pending, gen, alarm, request, pairingStanding, shown, shownOld>> /\ UNCHANGED Env
Up ==
  /\ thumb = "down"
  /\ thumb' = "up" /\ inq' = Append(inq, "up")
  /\ UNCHANGED <<pending, gen, alarm, request, pairingStanding, events, lampAtDown, shown, shownOld, downOld, downShown>> /\ UNCHANGED Env
Wait ==           \* a second passes: every settle runs out
  /\ (aRecent \/ pRecent \/ releasedRecent \/ ~shownOld)
  /\ aRecent' = FALSE /\ pRecent' = FALSE /\ releasedRecent' = FALSE /\ shownOld' = TRUE
  /\ UNCHANGED <<pending, gen, alarm, request, pairingStanding, lamp, promptSeen, genSeen,
                 requestedSeen, reqSeen, aArmed, aFor, pArmed, pFor, pressing, inq, events,
                 thumb, lampAtDown, shown, downOld, downShown, wrongAccept, wrongAnswer, alarmUnheard>>

\* ------------------------------------------------------------ one pass
LampOf(al, pe, ps) == IF al THEN "alarm" ELSE IF pe THEN "prompt" ELSE IF ps THEN "pairing" ELSE "other"

Settled(pr, rr) == ~pr /\ ~rr

\* the contact loop and press(), folded over the queued events
RECURSIVE Contacts(_, _)
Contacts(s, q) ==
  IF q = <<>> THEN s
  ELSE LET e == Head(q) IN
    IF e = "down" THEN
      \* a down after the arm keeps it: passes are atomic, so the arm came first
      Contacts([s EXCEPT !.pressing = TRUE], Tail(q))
    ELSE
      LET wasPress == s.pressing
          s1 == [s EXCEPT !.pressing = FALSE, !.releasedRecent = TRUE]
          s2 == IF ~wasPress THEN s1
                ELSE IF s1.aArmed THEN
                  [s1 EXCEPT !.aArmed = FALSE, !.pending = FALSE, !.accepted = TRUE]
                ELSE IF s1.alarm THEN [s1 EXCEPT !.alarm = FALSE, !.dismissed = TRUE]
                ELSE IF s1.pArmed THEN
                  [s1 EXCEPT !.pArmed = FALSE, !.answered = s1.request, !.request = None]
                ELSE s1
          s3 == IF wasPress /\ s.lampAtDown = "alarm" /\ s1.alarm /\ ~s2.dismissed
                THEN [s2 EXCEPT !.unheard = TRUE] ELSE s2
      IN Contacts(s3, Tail(q))

Pass ==
  LET lp == LampOf(alarm, pending, pairingStanding)
      \* sync_prompt
      \* FixPrompt: the prompt is asked again whenever the lamp starts or stops showing it
      askP == pending /= promptSeen \/ gen /= genSeen
              \/ (FixPrompt /\ (lp = "prompt") /= (lamp = "prompt"))
      a1 == IF askP THEN FALSE ELSE aArmed
      ar0 == IF askP THEN TRUE ELSE aRecent
      \* sync_pairing
      p0 == IF lp /= "pairing" THEN FALSE ELSE pArmed
      req == request /= None
      \* FixRequester: the gesture is asked again when another Go asks, or the lamp comes back
      askR == req /= requestedSeen
              \/ (FixRequester /\ (request /= reqSeen \/ (lp = "pairing") /= (lamp = "pairing")))
      p1 == IF askR THEN FALSE ELSE p0
      pr1 == IF askR THEN TRUE ELSE pRecent
      s0 == [pending |-> pending, alarm |-> alarm, request |-> request,
             aArmed |-> a1, pArmed |-> p1, pressing |-> pressing,
             releasedRecent |-> releasedRecent, accepted |-> FALSE, dismissed |-> FALSE,
             answered |-> None, unheard |-> FALSE, lampAtDown |-> lampAtDown]
      sh == [c |-> lp, g |-> IF lp = "prompt" THEN gen ELSE 0,
             r |-> IF lp = "pairing" THEN request ELSE None]
      s == Contacts(s0, inq)
      \* arm_once_quiet for each
      armP == req /\ ~s.pArmed /\ lp = "pairing" /\ Settled(s.pressing, s.releasedRecent) /\ ~pr1
      armA == pending /\ ~s.aArmed /\ lp = "prompt" /\ Settled(s.pressing, s.releasedRecent) /\ ~ar0
  IN
  /\ lamp' = lp
  /\ promptSeen' = pending /\ genSeen' = gen
  /\ requestedSeen' = req /\ reqSeen' = request
  /\ pending' = s.pending /\ alarm' = s.alarm /\ request' = s.request
  /\ pairingStanding' = (s.request /= None)
  /\ pressing' = s.pressing /\ releasedRecent' = s.releasedRecent
  /\ aArmed' = (s.aArmed \/ armA) /\ aRecent' = ar0
  /\ aFor' = IF armA THEN gen ELSE aFor
  /\ pArmed' = (s.pArmed \/ armP) /\ pRecent' = pr1
  /\ pFor' = IF armP THEN request ELSE pFor
  /\ inq' = <<>>
  /\ shown' = sh /\ shownOld' = (shownOld /\ sh = shown)
  \* a press accepted a prompt the lamp did not show as the thumb went down
  /\ wrongAccept' = (wrongAccept \/ (s.accepted /\ (lampAtDown /= "prompt" \/ ~downOld
                                                       \/ downShown.g /= gen)))
  \* a press answered a Go other than the one whose request armed the gesture
  /\ wrongAnswer' = (wrongAnswer \/ (s.answered /= None /\ (lampAtDown /= "pairing" \/ ~downOld
                                                             \/ s.answered /= downShown.r)))
  \* the lamp showed the alarm as the thumb went down, and the press did not dismiss it
  /\ alarmUnheard' = (alarmUnheard \/ s.unheard)
  /\ UNCHANGED <<gen, events, thumb, lampAtDown, downOld, downShown>>

Next == Stage \/ Unstage \/ AlarmOn \/ AlarmOff \/ (\E r \in Gos \cup {None} : SetRequest(r))
        \/ Down \/ Up \/ Wait \/ Pass

Spec == Init /\ [][Next]_vars

PressAcceptsShownPrompt == ~wrongAccept
PressAnswersArmedGo == ~wrongAnswer
AlarmPressDismisses == ~alarmUnheard
=============================================================================

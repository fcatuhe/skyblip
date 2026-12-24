------------------------- MODULE ScreenTestLookBack -------------------------
\* Models screen_test_controller.js look-back (#lookBack / #keep), manual send,
\* Start, and link drop/reconnect interleavings on a Go that may hold a prior
\* screen test session in flash, allowing overlapping in-flight coroutines.
EXTENDS Naturals, Sequences

CONSTANTS Guard, Drops, MaxRuns

None == 0
NoAns == {}
FullAns == {1}

VARIABLES
    linked,
    goState,
    flash,
    nextSid,
    runsLeft,
    dropsLeft,
    started, watched, looked, looking, keeping, fetched, kept, sent, sending,
    answers,
    runGen, lookGen,
    sentSid,
    lbs,
    snds,
    server

vars == <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
          started, watched, looked, looking, keeping, fetched, kept, sent, sending,
          answers, runGen, lookGen, sentSid, lbs, snds, server>>

Init ==
    /\ linked = TRUE
    /\ goState = "idle"
    /\ flash = 1
    /\ nextSid = 2
    /\ runsLeft = MaxRuns
    /\ dropsLeft = Drops
    /\ started = FALSE
    /\ watched = FALSE
    /\ looked = FALSE
    /\ looking = FALSE
    /\ keeping = FALSE
    /\ fetched = None
    /\ kept = FALSE
    /\ sent = FALSE
    /\ sending = FALSE
    /\ answers = NoAns
    /\ runGen = 0
    /\ lookGen = 0
    /\ sentSid = None
    /\ lbs = {}
    /\ snds = {}
    /\ server = [s \in 1..(MaxRuns + 1) |-> NoAns]

Ended == watched /\ goState = "idle"
Busy == ~Ended /\ (goState = "running" \/ started)
StartShown == linked /\ ~Busy /\ ~(Ended /\ ~sent /\ ~kept)
SendShown == linked /\ Ended
Fetching == \E l \in lbs : l.st = "fetch" /\ ~l.aborted
SendEnabled == SendShown /\ answers = FullAns /\ ~sent /\ ~sending /\ (Guard => (~looking /\ ~keeping)) /\ ~Fetching

BeginLookBack ==
    /\ linked /\ goState = "idle"
    /\ ~looking /\ ~keeping /\ ~looked /\ ~kept
    /\ (Ended \/ (~watched /\ ~started))
    /\ looking' = TRUE
    /\ lbs' = lbs \cup {[st |-> "fetch", run |-> runGen, look |-> lookGen, sid |-> flash, ans |-> NoAns, aborted |-> FALSE]}
    /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                   started, watched, looked, keeping, fetched, kept, sent, sending,
                   answers, runGen, lookGen, sentSid, snds, server>>

FinishFetch ==
    \E l \in lbs :
        /\ l.st = "fetch"
        /\ IF Guard /\ (l.run # runGen \/ l.look # lookGen)
           THEN /\ lbs' = lbs \ {l}
                /\ UNCHANGED <<looking, keeping, looked, watched, fetched>>
           ELSE IF l.aborted
           THEN /\ looking' = FALSE
                /\ looked' = TRUE
                /\ lbs' = lbs \ {l}
                /\ UNCHANGED <<keeping, watched, fetched>>
           ELSE /\ looking' = FALSE
                /\ keeping' = IF Guard THEN TRUE ELSE FALSE
                /\ looked' = IF Guard THEN looked ELSE TRUE
                /\ watched' = TRUE
                /\ fetched' = l.sid
                /\ lbs' = (lbs \ {l}) \cup {[l EXCEPT !.st = "keep", !.ans = answers]}
        /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                       started, kept, sent, sending, answers, runGen, lookGen, sentSid, snds, server>>

FinishKeep ==
    \E l \in lbs :
        /\ l.st = "keep"
        /\ server' = [server EXCEPT ![l.sid] = l.ans]
        /\ lbs' = lbs \ {l}
        /\ IF Guard /\ l.run # runGen
           THEN UNCHANGED <<keeping, looked, kept, sent, sentSid>>
           ELSE /\ keeping' = FALSE
                /\ looked' = TRUE
                /\ kept' = TRUE
                /\ sent' = (sent \/ l.ans = FullAns)
                /\ sentSid' = IF l.ans = FullAns THEN l.sid ELSE sentSid
        /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                       started, watched, looking, fetched, sending, answers, runGen, lookGen, snds>>

Start ==
    /\ StartShown /\ runsLeft > 0
    /\ runsLeft' = runsLeft - 1
    /\ goState' = "running"
    /\ started' = TRUE
    /\ watched' = FALSE
    /\ fetched' = None
    /\ kept' = FALSE
    /\ looking' = FALSE
    /\ keeping' = FALSE
    /\ looked' = FALSE
    /\ sent' = FALSE
    /\ sending' = FALSE
    /\ sentSid' = None
    /\ answers' = NoAns
    /\ runGen' = runGen + 1
    /\ lookGen' = lookGen + 1
    /\ UNCHANGED <<linked, flash, nextSid, dropsLeft, lbs, snds, server>>

GoFinish ==
    /\ goState = "running"
    /\ goState' = "idle"
    /\ flash' = nextSid
    /\ nextSid' = nextSid + 1
    /\ watched' = IF linked THEN TRUE ELSE watched
    /\ UNCHANGED <<linked, runsLeft, dropsLeft, started, looked, looking, keeping, fetched, kept,
                   sent, sending, answers, runGen, lookGen, sentSid, lbs, snds, server>>

AnswerAll ==
    /\ linked /\ (goState = "running" \/ Ended) /\ answers # FullAns
    /\ answers' = FullAns
    /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                   started, watched, looked, looking, keeping, fetched, kept, sent, sending,
                   runGen, lookGen, sentSid, lbs, snds, server>>

BeginSend ==
    /\ SendEnabled
    /\ sending' = TRUE
    /\ snds' = snds \cup {[st |-> "post", run |-> runGen, sid |-> IF fetched # None THEN fetched ELSE flash, ans |-> answers]}
    /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                   started, watched, looked, looking, keeping, fetched, kept, sent, answers,
                   runGen, lookGen, sentSid, lbs, server>>

FinishSend ==
    \E s \in snds :
        /\ s.st = "post"
        /\ server' = [server EXCEPT ![s.sid] = s.ans]
        /\ snds' = snds \ {s}
        /\ IF Guard /\ s.run # runGen
           THEN UNCHANGED <<sending, sent, sentSid>>
           ELSE /\ sending' = FALSE
                /\ sent' = TRUE
                /\ sentSid' = s.sid
        /\ UNCHANGED <<linked, goState, flash, nextSid, runsLeft, dropsLeft,
                       started, watched, looked, looking, keeping, fetched, kept, answers, runGen, lookGen, lbs>>

Drop ==
    /\ linked /\ dropsLeft > 0
    /\ dropsLeft' = dropsLeft - 1
    /\ linked' = FALSE
    /\ started' = FALSE
    /\ looked' = FALSE
    /\ looking' = IF Guard THEN FALSE ELSE looking
    /\ lookGen' = IF Guard /\ looking THEN lookGen + 1 ELSE lookGen
    /\ lbs' = {IF l.st = "fetch" THEN [l EXCEPT !.aborted = TRUE] ELSE l : l \in lbs}
    /\ UNCHANGED <<goState, flash, nextSid, runsLeft, watched, keeping, fetched, kept, sent, sending,
                   answers, runGen, sentSid, snds, server>>

Reconnect ==
    /\ ~linked
    /\ linked' = TRUE
    /\ UNCHANGED <<goState, flash, nextSid, runsLeft, dropsLeft,
                   started, watched, looked, looking, keeping, fetched, kept, sent, sending,
                   answers, runGen, lookGen, sentSid, lbs, snds, server>>

Next ==
    \/ BeginLookBack \/ FinishFetch \/ FinishKeep
    \/ Start \/ GoFinish \/ AnswerAll \/ BeginSend \/ FinishSend
    \/ Drop \/ Reconnect

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ linked \in BOOLEAN
    /\ goState \in {"idle", "running"}
    /\ flash \in 1..(MaxRuns + 1)

SentMatchesFlash ==
    sent /\ goState = "idle" /\ lbs = {} /\ snds = {} => sentSid = flash

ServerHasFullAnswers ==
    sent /\ goState = "idle" /\ lbs = {} /\ snds = {} => server[sentSid] = FullAns

DropNeverStrands ==
    linked /\ goState = "idle" /\ (Ended \/ (~watched /\ ~started)) /\ ~kept /\ lbs = {} => ~looked

=============================================================================

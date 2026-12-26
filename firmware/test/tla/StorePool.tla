----------------------------- MODULE StorePool -----------------------------
(* Dual-ring flash store: SectorAllocator (core/store/sector_allocator.cpp),
   RecordStore (products/common/services/record_store.cpp) and RecordPool::scan
   (record_pool.cpp) over N physical NOR flash sectors, with erase faults and
   power loss.
   Each physical sector s \in 1..N tracks on-flash ownership/sequence
   (flashOwner, flashSeq) and in-RAM allocator ownership/sequence (ramOwner,
   ramSeq), plus each ring's reserved spare (spareRes, spareSec, spareErs).
   Bug toggles:
     RoomCheckPrepares: TRUE models RecordStore::room_beyond_this_sector calling
       allocator.prepare(owner) instead of a read-only check.
     EraseAfterEvict: TRUE models prepare_spare / claim_sector mutating the
       allocator before pool.erase succeeds, so a failed erase leaves an intact
       flash sector marked free in RAM.
     KeepSpareOnClose: TRUE models close_session keeping an unused spare
       reserved after end_session, starving the other ring. *)
EXTENDS Naturals, FiniteSets

CONSTANTS N, Floor, MaxSeq, MaxBoots,
          RoomCheckPrepares, EraseAfterEvict, KeepSpareOnClose

Rings == {"Flights", "Diagnostics"}
Sectors == 1..N

VARIABLES
    flashOwner, flashSeq,
    ramOwner, ramSeq,
    spareRes, spareSec, spareErs,
    open,
    seq, newest, claimedAny,
    boots, resurrected, starvedByClosedSpare

vars == <<flashOwner, flashSeq,
          ramOwner, ramSeq,
          spareRes, spareSec, spareErs,
          open,
          seq, newest, claimedAny,
          boots, resurrected, starvedByClosedSpare>>

Owned(r) == Cardinality({s \in Sectors : ramOwner[s] = r})
Reserved(s) == \E r \in Rings : spareRes[r] /\ spareSec[r] = s
FreeSectors == {s \in Sectors : ramOwner[s] = "None" /\ ~Reserved(s)}
HasOldest(r) == \E s \in Sectors : ramOwner[s] = r

Oldest(r) ==
    CHOOSE s \in Sectors :
        ramOwner[s] = r /\ \A t \in Sectors : ramOwner[t] = r => ramSeq[s] <= ramSeq[t]

Frontier(r) ==
    CHOOSE s \in Sectors :
        ramOwner[s] = r /\ \A t \in Sectors : ramOwner[t] = r => ramSeq[s] >= ramSeq[t]

Evictable(r) == HasOldest(r) /\ Oldest(r) # Frontier(r)

CanChoose(r) ==
    \/ FreeSectors # {}
    \/ (r = "Flights" /\ (Evictable("Diagnostics") \/ Evictable("Flights")))
    \/ (r = "Diagnostics" /\ ((Owned("Flights") > Floor /\ Evictable("Flights"))
                              \/ Evictable("Diagnostics")))

NextFree ==
    LET start == IF claimedAny THEN (newest % N) + 1 ELSE 1
        step == CHOOSE k \in 0..(N - 1) :
                    LET c == ((start - 1 + k) % N) + 1
                    IN /\ c \in FreeSectors
                       /\ \A j \in 0..(k - 1) : (((start - 1 + j) % N) + 1) \notin FreeSectors
    IN ((start - 1 + step) % N) + 1

Chosen(r) ==
    IF FreeSectors # {} THEN NextFree
    ELSE IF r = "Flights" THEN
        IF Evictable("Diagnostics") THEN Oldest("Diagnostics")
        ELSE Oldest("Flights")
    ELSE
        IF Owned("Flights") > Floor /\ Evictable("Flights") THEN Oldest("Flights")
        ELSE Oldest("Diagnostics")

Init ==
    /\ flashOwner = [s \in Sectors |-> "None"]
    /\ flashSeq   = [s \in Sectors |-> 0]
    /\ ramOwner   = [s \in Sectors |-> "None"]
    /\ ramSeq     = [s \in Sectors |-> 0]
    /\ spareRes   = [r \in Rings |-> FALSE]
    /\ spareSec   = [r \in Rings |-> 0]
    /\ spareErs   = [r \in Rings |-> FALSE]
    /\ open       = [r \in Rings |-> FALSE]
    /\ seq        = 0
    /\ newest     = 0
    /\ claimedAny = FALSE
    /\ boots = 0
    /\ resurrected = FALSE
    /\ starvedByClosedSpare = FALSE

OpenSession(r) ==
    /\ ~open[r]
    /\ open' = [open EXCEPT ![r] = TRUE]
    /\ UNCHANGED <<flashOwner, flashSeq, ramOwner, ramSeq,
                   spareRes, spareSec, spareErs,
                   seq, newest, claimedAny,
                   boots, resurrected, starvedByClosedSpare>>

CloseSession(r) ==
    /\ open[r]
    /\ open' = [open EXCEPT ![r] = FALSE]
    /\ IF ~KeepSpareOnClose
       THEN /\ spareRes' = [spareRes EXCEPT ![r] = FALSE]
            /\ spareSec' = [spareSec EXCEPT ![r] = 0]
            /\ spareErs' = [spareErs EXCEPT ![r] = FALSE]
       ELSE UNCHANGED <<spareRes, spareSec, spareErs>>
    /\ UNCHANGED <<flashOwner, flashSeq, ramOwner, ramSeq,
                   seq, newest, claimedAny,
                   boots, resurrected, starvedByClosedSpare>>

RoomCheck ==
    /\ open["Diagnostics"]
    /\ IF RoomCheckPrepares /\ ~spareRes["Diagnostics"] /\ CanChoose("Diagnostics")
       THEN LET s == Chosen("Diagnostics")
            IN /\ spareRes' = [spareRes EXCEPT !["Diagnostics"] = TRUE]
               /\ spareSec' = [spareSec EXCEPT !["Diagnostics"] = s]
               /\ spareErs' = [spareErs EXCEPT !["Diagnostics"] = FALSE]
               /\ ramOwner' = [ramOwner EXCEPT ![s] = "None"]
               /\ ramSeq'   = [ramSeq   EXCEPT ![s] = 0]
       ELSE UNCHANGED <<spareRes, spareSec, spareErs, ramOwner, ramSeq>>
    /\ UNCHANGED <<flashOwner, flashSeq, open, seq, newest, claimedAny,
                   boots, resurrected, starvedByClosedSpare>>

PrepareSpare(r) ==
    /\ open[r]
    /\ ~spareErs[r]
    /\ (spareRes[r] \/ CanChoose(r))
    /\ LET s == IF spareRes[r] THEN spareSec[r] ELSE Chosen(r)
       IN \E eraseOk \in BOOLEAN :
          IF eraseOk
          THEN /\ flashOwner' = [flashOwner EXCEPT ![s] = "None"]
               /\ flashSeq'   = [flashSeq   EXCEPT ![s] = 0]
               /\ ramOwner'   = [ramOwner   EXCEPT ![s] = "None"]
               /\ ramSeq'     = [ramSeq     EXCEPT ![s] = 0]
               /\ spareRes'   = [spareRes   EXCEPT ![r] = TRUE]
               /\ spareSec'   = [spareSec   EXCEPT ![r] = s]
               /\ spareErs'   = [spareErs   EXCEPT ![r] = TRUE]
               /\ UNCHANGED <<newest, claimedAny>>
          ELSE IF EraseAfterEvict
          THEN /\ ramOwner'   = [ramOwner   EXCEPT ![s] = "None"]
               /\ ramSeq'     = [ramSeq     EXCEPT ![s] = 0]
               /\ spareRes'   = [spareRes   EXCEPT ![r] = TRUE]
               /\ spareSec'   = [spareSec   EXCEPT ![r] = s]
               /\ spareErs'   = [spareErs   EXCEPT ![r] = FALSE]
               /\ UNCHANGED <<flashOwner, flashSeq, newest, claimedAny>>
          ELSE /\ newest'     = s
               /\ claimedAny' = TRUE
               /\ UNCHANGED <<flashOwner, flashSeq, ramOwner, ramSeq,
                              spareRes, spareSec, spareErs>>
    /\ UNCHANGED <<open, seq,
                   boots, resurrected, starvedByClosedSpare>>

ClaimSector(r) ==
    /\ open[r]
    /\ seq < MaxSeq
    /\ IF spareRes[r] \/ CanChoose(r)
       THEN LET s == IF spareRes[r] THEN spareSec[r] ELSE Chosen(r)
                wasErased == spareRes[r] /\ spareErs[r]
                nextSeq == seq + 1
            IN /\ \E eraseOk \in (IF wasErased THEN {TRUE} ELSE BOOLEAN),
                     headerOk \in BOOLEAN :
                  IF ~eraseOk
                  THEN IF EraseAfterEvict
                       THEN /\ ramOwner'   = [ramOwner EXCEPT ![s] = "None"]
                            /\ ramSeq'     = [ramSeq   EXCEPT ![s] = 0]
                            /\ spareRes'   = [spareRes EXCEPT ![r] = FALSE]
                            /\ spareSec'   = [spareSec EXCEPT ![r] = 0]
                            /\ spareErs'   = [spareErs EXCEPT ![r] = FALSE]
                            /\ seq'        = nextSeq
                            /\ newest'     = s
                            /\ claimedAny' = TRUE
                            /\ UNCHANGED <<flashOwner, flashSeq>>
                       ELSE /\ newest'     = s
                            /\ claimedAny' = TRUE
                            /\ UNCHANGED <<flashOwner, flashSeq, ramOwner, ramSeq,
                                           spareRes, spareSec, spareErs, seq>>
                  ELSE IF ~headerOk
                  THEN /\ flashOwner' = [flashOwner EXCEPT ![s] = "None"]
                       /\ flashSeq'   = [flashSeq   EXCEPT ![s] = 0]
                       /\ ramOwner'   = [ramOwner   EXCEPT ![s] = "None"]
                       /\ ramSeq'     = [ramSeq     EXCEPT ![s] = 0]
                       /\ spareRes'   = [spareRes   EXCEPT ![r] = FALSE]
                       /\ spareSec'   = [spareSec   EXCEPT ![r] = 0]
                       /\ spareErs'   = [spareErs   EXCEPT ![r] = FALSE]
                       /\ seq'        = nextSeq
                       /\ newest'     = s
                       /\ claimedAny' = TRUE
                  ELSE /\ flashOwner' = [flashOwner EXCEPT ![s] = r]
                       /\ flashSeq'   = [flashSeq   EXCEPT ![s] = nextSeq]
                       /\ ramOwner'   = [ramOwner   EXCEPT ![s] = r]
                       /\ ramSeq'     = [ramSeq     EXCEPT ![s] = nextSeq]
                       /\ spareRes'   = [spareRes   EXCEPT ![r] = FALSE]
                       /\ spareSec'   = [spareSec   EXCEPT ![r] = 0]
                       /\ spareErs'   = [spareErs   EXCEPT ![r] = FALSE]
                       /\ seq'        = nextSeq
                       /\ newest'     = s
                       /\ claimedAny' = TRUE
               /\ UNCHANGED starvedByClosedSpare
       ELSE LET other == IF r = "Flights" THEN "Diagnostics" ELSE "Flights"
            IN /\ starvedByClosedSpare' =
                    (starvedByClosedSpare \/ (~open[other] /\ spareRes[other]))
               /\ UNCHANGED <<flashOwner, flashSeq, ramOwner, ramSeq,
                              spareRes, spareSec, spareErs,
                              seq, newest, claimedAny>>
    /\ UNCHANGED <<open, boots, resurrected>>

PowerLoss ==
    /\ boots < MaxBoots
    /\ boots' = boots + 1
    /\ resurrected' = (resurrected \/ \E s \in Sectors :
                          flashOwner[s] # "None" /\ ramOwner[s] = "None")
    /\ ramOwner' = flashOwner
    /\ ramSeq'   = flashSeq
    /\ spareRes' = [r \in Rings |-> FALSE]
    /\ spareSec' = [r \in Rings |-> 0]
    /\ spareErs' = [r \in Rings |-> FALSE]
    /\ open'     = [r \in Rings |-> FALSE]
    /\ IF \E s \in Sectors : flashOwner[s] # "None"
       THEN LET top == CHOOSE s \in Sectors :
                         flashOwner[s] # "None" /\
                         \A t \in Sectors : flashOwner[t] # "None" => flashSeq[s] >= flashSeq[t]
            IN /\ seq' = flashSeq[top]
               /\ newest' = top
               /\ claimedAny' = TRUE
       ELSE /\ seq' = 0 /\ newest' = 0 /\ claimedAny' = FALSE
    /\ UNCHANGED <<flashOwner, flashSeq, starvedByClosedSpare>>

Next ==
    \/ \E r \in Rings : OpenSession(r) \/ CloseSession(r) \/ PrepareSpare(r) \/ ClaimSector(r)
    \/ RoomCheck
    \/ PowerLoss

Spec == Init /\ [][Next]_vars

RamMatchesFlash ==
    \A s \in Sectors : ramOwner[s] = flashOwner[s] /\ ramSeq[s] = flashSeq[s]

NoResurrection == ~resurrected

NoStarvedByClosedSpare == ~starvedByClosedSpare
=============================================================================

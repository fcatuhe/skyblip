---------------------------- MODULE StationOta ----------------------------
(* Autonomous Wi-Fi OTA and local BLE/USB DFU staging arbitration on skyPost
   (skypost::UpdateService::tick and reserve_staging). When Wi-Fi stays up
   while install terms (idle time, power, health) drop mid-download or
   mid-verify, UpdateService must yield staging back to Waiting so local DFU
   is not refused with busy and resumed transfers start cleanly from byte 0. *)
EXTENDS Integers

CONSTANTS YieldOnTermsLost

VARIABLES
  wifi,          \* Wi-Fi connected
  terms,         \* may_install: idle >= 15 min /\ power_allows /\ health.proven
  settled,       \* UpdateService::tick has observed the current wifi/terms
  stage,         \* UpdateStage: "up_to_date","waiting","downloading","verifying","rebooting","failed"
  stored,        \* chunks written to slot1 by Wi-Fi OTA (0..2)
  reserved,      \* staging_reserved_ held by local BLE/USB DFU
  busyWhenPaused \* local DFU refused with busy after tick saw ~terms

vars == <<wifi, terms, settled, stage, stored, reserved, busyWhenPaused>>

Stages == {"up_to_date", "waiting", "downloading", "verifying", "rebooting", "failed"}
WritesStaging == stage \in {"downloading", "verifying"}

Init ==
  /\ wifi = TRUE
  /\ terms = TRUE
  /\ settled = TRUE
  /\ stage = "up_to_date"
  /\ stored = 0
  /\ reserved = FALSE
  /\ busyWhenPaused = FALSE

WifiToggle ==
  /\ stage # "rebooting"
  /\ wifi' = ~wifi
  /\ terms' = IF wifi' THEN terms ELSE FALSE
  /\ settled' = FALSE
  /\ UNCHANGED <<stage, stored, reserved, busyWhenPaused>>

TermsToggle ==
  /\ wifi /\ stage # "rebooting"
  /\ terms' = ~terms
  /\ settled' = FALSE
  /\ UNCHANGED <<wifi, stage, stored, reserved, busyWhenPaused>>

\* UpdateService::tick when confirmed and ~staging_reserved_
Tick ==
  /\ ~reserved /\ stage # "rebooting"
  /\ settled' = TRUE
  /\ IF ~wifi
       THEN IF WritesStaging
              THEN /\ stage' = "failed" /\ stored' = 0
                   /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
              ELSE UNCHANGED <<wifi, terms, stage, stored, reserved, busyWhenPaused>>
     ELSE CASE stage = "up_to_date" \/ stage = "failed" ->
                 /\ stage' = "waiting" /\ stored' = 0
                 /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
            [] stage = "waiting" ->
                 IF terms
                   THEN /\ stage' = "downloading" /\ stored' = 1
                        /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
                   ELSE UNCHANGED <<wifi, terms, stage, stored, reserved, busyWhenPaused>>
            [] stage = "downloading" ->
                 IF terms
                   THEN /\ IF stored < 2
                             THEN /\ stored' = stored + 1 /\ stage' = "downloading"
                             ELSE /\ stored' = stored /\ stage' = "verifying"
                        /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
                   ELSE IF YieldOnTermsLost
                          THEN /\ stage' = "waiting" /\ stored' = 0
                               /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
                          ELSE UNCHANGED <<wifi, terms, stage, stored, reserved, busyWhenPaused>>
            [] stage = "verifying" ->
                 IF terms
                   THEN /\ stage' = "rebooting"
                        /\ UNCHANGED <<wifi, terms, stored, reserved, busyWhenPaused>>
                   ELSE IF YieldOnTermsLost
                          THEN /\ stage' = "waiting" /\ stored' = 0
                               /\ UNCHANGED <<wifi, terms, reserved, busyWhenPaused>>
                          ELSE UNCHANGED <<wifi, terms, stage, stored, reserved, busyWhenPaused>>

\* Local BLE/USB DFU requests staging via UpdateService::reserve_staging()
LocalReserve ==
  /\ ~reserved
  /\ IF WritesStaging \/ stage = "rebooting"
       THEN /\ busyWhenPaused' = (busyWhenPaused \/ (settled /\ stage # "rebooting" /\ ~terms))
            /\ UNCHANGED <<wifi, terms, settled, stage, stored, reserved>>
       ELSE /\ reserved' = TRUE
            /\ UNCHANGED <<wifi, terms, settled, stage, stored, busyWhenPaused>>

LocalRelease ==
  /\ reserved /\ stage # "rebooting"
  /\ reserved' = FALSE
  /\ UNCHANGED <<wifi, terms, settled, stage, stored, busyWhenPaused>>

LocalInstall ==
  /\ reserved /\ stage # "rebooting"
  /\ stage' = "rebooting"
  /\ UNCHANGED <<wifi, terms, settled, stored, reserved, busyWhenPaused>>

Reboot ==
  /\ stage = "rebooting"
  /\ stage' = "up_to_date" /\ stored' = 0 /\ reserved' = FALSE /\ settled' = TRUE
  /\ UNCHANGED <<wifi, terms, busyWhenPaused>>

Next == WifiToggle \/ TermsToggle \/ Tick \/ LocalReserve \/ LocalRelease \/ LocalInstall \/ Reboot

Spec == Init /\ [][Next]_vars

TypeOK ==
  /\ wifi \in BOOLEAN
  /\ terms \in BOOLEAN
  /\ settled \in BOOLEAN
  /\ stage \in Stages
  /\ stored \in 0..2
  /\ reserved \in BOOLEAN
  /\ busyWhenPaused \in BOOLEAN

SingleStagingOwner ==
  ~(WritesStaging /\ reserved)

WaitingStartsClean ==
  (stage = "waiting") => (stored = 0)

LocalNotStarvedWhenPaused ==
  ~busyWhenPaused

=============================================================================

# Tuning

Every constant the firmware's behavior is tuned by: what the device claims about
itself, what the glass says, what goes on the air, and how often. Generated from
the sources by `scripts/tuning_index.py`, and diffed in CI.

Out of scope, deliberately: `firmware/hardware/`, `firmware/boards/` and
`firmware/ports/`. Those figures come from datasheets, under the datasheet's
name. Anything a pilot can change is a setting rather than a tuning, and lives
in `firmware/products/skyblip_go/settings.h`.

The names read `k<Subject><Mechanism><Unit>`. A hold, a settle, a floor and a
period are four different things that all read as "a delay" in conversation:

| Mechanism | What it means |
|---|---|
| Hold | evidence must persist this long before the state flips |
| Settle | wait this long after an event before trusting what follows |
| Floor | a lower bound, in the unit the name ends in |
| Ceiling | an upper bound, in the unit the name ends in |
| Period | fixed cadence |
| Window | the span a measurement or a budget is taken over |
| Damping | the time constant a reading is damped by, 63% of a step shown after it |
| MaxAge | past this an input stops counting as evidence |
| Stale | past this a reading leaves the glass |
| Forget | past this the record itself is dropped |
| Samples | consecutive samples that must agree |
| Fixes | consecutive fixes that must agree |

## `firmware/core/annunciation`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kShortestBlipEarCanPlaceMs` | 90 | milliseconds | - |
| `kTuneSixteenthMs` | `kShortestBlipEarCanPlaceMs` = 90 | milliseconds | - |
| `kAdvisorySkyMs` | `2 * kTuneSixteenthMs` = 180 | milliseconds | - |
| `kAdvisoryBlipMs` | `kTuneSixteenthMs` = 90 | milliseconds | - |
| `kAdvisoryRestMs` | `3 * kTuneSixteenthMs` = 270 | milliseconds | - |
| `kAdvisoryLongBlipMs` | `3 * kTuneSixteenthMs` = 270 | milliseconds | - |
| `kFirstFixTempoBpm` | 200 | beats per minute | - |
| `kFirstFixEighthMs` | `60000 / kFirstFixTempoBpm / 2` = 150 | milliseconds | - |
| `kFirstFixNoteMs` | `(7 * kFirstFixEighthMs + 9 / 2) / 9` = 117 | milliseconds | - |
| `kFirstFixNextBeatMs` | `kFirstFixEighthMs - kFirstFixNoteMs` = 33 | milliseconds | - |
| `kFirstFixSkipBeatMs` | `2 * kFirstFixEighthMs - kFirstFixNoteMs` = 183 | milliseconds | - |
| `kFirstFixLastNoteMs` | `2 * kFirstFixEighthMs` = 300 | milliseconds | - |
| `kPeerLostNoteMs` | `3 * kTuneSixteenthMs` = 270 | milliseconds | - |
| `kReannounceRestMs` | `kTuneSixteenthMs` = 90 | milliseconds | - |
| `kShortestAlarmPhaseMs` | `std::min( {shortest_phase_ms(kAdvisoryTune), shortest_phase_ms(kPeerLostTune), kReannounceRestMs})` | milliseconds | - |
| `kAnnunciatorOnCeilingMs` | 2000 (2 s) | milliseconds | Ceiling |

## `firmware/core/comms`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kDiagnosticsRefreshPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kNonceForgetMs` | `10u * 60u * 1000u` = 600000 (10 min) | milliseconds | Forget |
| `kIntoCeilingMs` | 999 | milliseconds | Ceiling |
| `kAltitudeFloorM` | `to_metres(Feet(kPressureAltitudeFloorFt - kHeightDifferenceCeilingFt)).value` | metres | Floor |
| `kAltitudeCeilingM` | `to_metres(Feet(kPressureAltitudeCeilingFt + kHeightDifferenceCeilingFt)).value` | metres | Ceiling |
| `kPositionMaxAgeMs` | 4000 (4 s) | milliseconds | MaxAge |
| `kHealthMaxAgeMs` | 3000 (3 s) | milliseconds | MaxAge |
| `kUtcMaxAgeMs` | `timing::kUtcReferenceMaxAgeMs` = 2000000 (33.3333 min) | milliseconds | MaxAge |

## `firmware/core/diagnostics`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kDutyPeriodCeilingMs` | 60000 (1 min) | milliseconds | Ceiling |
| `kPowerRunRecordPeriodMs` | 30000 (30 s) | milliseconds | Period |
| `kModeSContextPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kStageMarginStepUs` | 10 | microseconds | - |
| `kMaxRecords` | 64 | records | - |

## `firmware/core/events`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAdsbQueueDrainWindowMs` | 100 | milliseconds | Window |
| `kStampReachUs` | 2000000 (2000 ms) | microseconds | - |

## `firmware/core/flight`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kTurnCeilingDps` | 30 | degrees per second | Ceiling |
| `kClimbWindowFloorMs` | 500 | milliseconds | Floor |
| `kClimbWindowCeilingMs` | 10000 (10 s) | milliseconds | Ceiling |
| `kClimbWindowSlackMs` | 125 | milliseconds | Window |
| `kExtrapolationCeilingMs` | 1500 (1.5 s) | milliseconds | Ceiling |
| `kLevelFlightMg` | 1000 | thousandths of g | - |
| `kResultantFloorMg` | 200 | thousandths of g | Floor |
| `kIndicatedStaleMs` | 2000 (2 s) | milliseconds | Stale |
| `kIndicatedDampingSamples` | 4 | samples | Damping |
| `kIndicatedRateDampingMs` | 2000 (2 s) | milliseconds | Damping |
| `kLogStatusPeriodMs` | 60000 (1 min) | milliseconds | Period |
| `kLogEventBacklogRecords` | 16 | records | - |
| `kTimeOffsetCeilingS` | `0xFFFF` = 65535 | seconds | Ceiling |
| `kLogRecordPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kLogPreTakeoffRecords` | 60 | records | - |
| `kLogStillHoldMs` | 120000 (2 min) | milliseconds | Hold |
| `kSlipFullScaleMg` | 200 | thousandths of g | - |
| `kFlightSpeedMmS` | 12000 (12 m/s) | millimetres per second | - |
| `kLandingSpeedMmS` | 8000 (8 m/s) | millimetres per second | - |
| `kRollingSpeedMmS` | 1500 (1.5 m/s) | millimetres per second | - |
| `kGroundSpeedMmS` | 1000 (1 m/s) | millimetres per second | - |
| `kLandingHoldMs` | 10000 (10 s) | milliseconds | Hold |
| `kSpeedMaxAgeMs` | `kLandingHoldMs` = 10000 (10 s) | milliseconds | MaxAge |
| `kTurnWindowMs` | 1000 (1 s) | milliseconds | Window |

## `firmware/core/gnss`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kFirstFixSettleMs` | 20000 (20 s) | milliseconds | Settle |
| `kRefixSettleMs` | 5000 (5 s) | milliseconds | Settle |
| `kSettleResidualM` | `flight::kFlightSpeedMmS / 1000` = 12 | metres | Settle |
| `kConvergedFixes` | 3 | fixes | Fixes |
| `kTornStampMs` | -2 | milliseconds | - |
| `kSpeedCeilingMmS` | 514444 (514.444 m/s) | millimetres per second | Ceiling |
| `kAltitudeCeilingM` | 100000 | metres | Ceiling |
| `kAltitudeFloorM` | -1000 | metres | Floor |
| `kSolutionLatencyCeilingMs` | 250 | milliseconds | Ceiling |
| `kStampToleranceMs` | 10 | milliseconds | - |
| `kQuarterMs` | 250 | milliseconds | - |
| `kSentenceMaxAgeMs` | 3500 (3.5 s) | milliseconds | MaxAge |

## `firmware/core/indication`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kShortestFlashEyeCanCatchMs` | 20 | milliseconds | - |
| `kShortestPhaseMs` | `shortest_phase_ms()` | milliseconds | - |
| `kUtcGridMs` | 60000 (1 min) | milliseconds | - |
| `kSignOnPulseMs` | 400 | milliseconds | - |
| `kSignOffPulseMs` | 150 | milliseconds | - |
| `kSignOffGapMs` | 150 | milliseconds | - |
| `kSignShortestPhaseMs` | `std::min(shortest_phase_ms(kSignOn), shortest_phase_ms(kSignOff))` | milliseconds | - |

## `firmware/core/power`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kBatteryPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kWindowSamples` | 3 | samples | Window |
| `kCableGoneHoldMs` | 300000 (5 min) | milliseconds | Hold |
| `kChargePassMs` | 50 | milliseconds | - |
| `kChargerSettleMs` | 2000 (2 s) | milliseconds | Settle |
| `kLevelSamples` | 3 | samples | Samples |
| `kRailSettleMs` | 20 | milliseconds | Settle |
| `kLongPressHoldMs` | 2000 (2 s) | milliseconds | Hold |
| `kParkSettleMs` | 3000 (3 s) | milliseconds | Settle |
| `kReleaseSettleMs` | 100 | milliseconds | Settle |
| `kStationTempStaleCeilingMs` | 30000 (30 s) | milliseconds | Ceiling |

## `firmware/core/protocol`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAlptasFixAgeCeilingMs` | 2500 (2.5 s) | milliseconds | Ceiling |
| `kFollowS` | 20 | seconds | - |
| `kPowerFlarmPcasRangeM` | 7408 | metres | - |
| `kNonDirectionalDistanceM` | `kPowerFlarmPcasRangeM` = 7408 | metres | - |
| `kLk8NoAltitudeM` | 99999 | metres | - |
| `kLk8NoVarioCmS` | 9999 | seconds | - |
| `kLk8AltitudeFloorM` | -1000 | metres | Floor |
| `kLk8AltitudeCeilingM` | `kLk8NoAltitudeM - 1` = 99998 | metres | Ceiling |
| `kLk8VarioCeilingCmS` | `kLk8NoVarioCmS - 1` = 9998 | seconds | Ceiling |
| `kLk8VarioFloorCmS` | `-kLk8VarioCeilingCmS` = -9998 | seconds | Floor |

## `firmware/core/radio`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kTxSpanCeilingUs` | 65535 (65.535 ms) | microseconds | Ceiling |
| `kEmitterMaxAgeS` | 180 | seconds | MaxAge |
| `kDistanceFloorM` | 20 | metres | Floor |
| `kDistanceCeilingM` | 30000 | metres | Ceiling |
| `kSignalDampingSamples` | 4 | samples | Damping |

## `firmware/core/store`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kSectorEraseCostMs` | 42 | milliseconds | - |
| `kSlotWriteCostMs` | 2 | milliseconds | - |
| `kPageWriteCostMs` | `kSlotWriteCostMs + 1` = 3 | milliseconds | - |

## `firmware/core/timing`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kCcaWindowUs` | 200 | microseconds | Window |
| `kDeadTimeCeilingUs` | 2000 (2 ms) | microseconds | Ceiling |
| `kDeferralUnitUs` | `adsl::kAirTimeMs * 1000` = 5000 (5 ms) | microseconds | - |
| `kDeferralFloorUs` | `adsl::kMBandBackoff.floor_us` | microseconds | Floor |
| `kDeferralCeilingUs` | `kDeferralUnits * kDeferralUnitUs` = 250000 (250 ms) | microseconds | Ceiling |
| `kTransmissionCeilingUs` | `adsl::kAirTimeMs * 1000` = 5000 (5 ms) | microseconds | Ceiling |
| `kSameFrequencyOffFloorMs` | `en300220::kSameFrequencyOffFloorMs` = 100 | milliseconds | Floor |
| `kCcaLeadUs` | `kCcaWindowUs + kDeadTimeCeilingUs` = 2200 (2.2 ms) | microseconds | - |
| `kWindowUs` | `PoliteAccess::kCcaWindowUs` | microseconds | Window |
| `kSamples` | 9 | samples | Samples |
| `kSampleSpacingUs` | `kWindowUs / (kSamples - 1)` | microseconds | - |
| `kMaxSamples` | 16 | samples | Samples |
| `kWindowMs` | `en300220::kDutyCycleWindowMs` = 3600000 (60 min) | milliseconds | Window |
| `kBucketMs` | `kWindowMs / kBuckets` = 514285 (8.57142 min) | milliseconds | - |
| `kBudgetMs` | `kWindowMs / 1000 * kLimitPermille` = 36000 (36 s) | milliseconds | - |
| `kWordWriteUs` | 41 | microseconds | - |
| `kPageEraseMs` | 85 | milliseconds | - |
| `kWorstWriteMs` | `kPageEraseMs + (kBlobWords * kWordWriteUs + 999) / 1000` = 93 | milliseconds | - |
| `kPartialEraseMs` | 4 | milliseconds | - |
| `kSettleMs` | 750 | milliseconds | Settle |
| `kDeferCeilingMs` | 3000 (3 s) | milliseconds | Ceiling |
| `kViewStaleMs` | 100 | milliseconds | Stale |
| `kUplinkWindowMs` | `{210, 440}` | milliseconds | Window |
| `kWindowAMs` | `{450, 820}` | milliseconds | Window |
| `kWindowBMs` | `{830, 1200}` | milliseconds | Window |
| `kSwitchMarginMs` | 2 | milliseconds | - |
| `kSwitchRetuneMs` | 5 | milliseconds | - |
| `kSwitchLeadMs` | 3 | milliseconds | - |
| `kCompletionAllowanceMs` | 5 | milliseconds | - |
| `kKeyToDoneMs` | `static_cast<int>(adsl::kAirTimeMs) + 1` | milliseconds | - |
| `kGroundEmitStartMs` | `kUplinkWindowMs.start_ms` | milliseconds | - |
| `kGroundEmitEndMs` | `kUplinkWindowMs.end_ms - kCompletionAllowanceMs` | milliseconds | - |
| `kWindowBSpillMs` | `dwell_of(kWindowBMs).end_ms - 1000` | milliseconds | Window |
| `kPpsHoldoverMs` | 60000 (1 min) | milliseconds | - |
| `kUtcReferenceMaxAgeMs` | 2000000 (33.3333 min) | milliseconds | MaxAge |
| `kPpsLockTailMs` | 3000 (3 s) | milliseconds | - |
| `kPpsEdgeMaxAgeMs` | `static_cast<uint32_t>(dwell_of(kWindowBMs).end_ms)` | milliseconds | MaxAge |
| `kRetuneUs` | 30 | microseconds | - |
| `kSwitchMarginUs` | `kSwitchMarginMs * 1000` = 2000 (2 ms) | microseconds | - |
| `kSwitchRetuneUs` | `kSwitchRetuneMs * 1000` = 5000 (5 ms) | microseconds | - |
| `kHoldoverGapUs` | 1500000 (1500 ms) | microseconds | - |
| `kAirTimeMs` | `adsl::kAirTimeMs` = 5 | milliseconds | - |
| `kStatusPeriodS` | `adsl::kStatusPeriodS` = 20 | seconds | Period |
| `kCycleS` | 20 | seconds | - |
| `kRetryStepS` | 2 | seconds | - |
| `kFixMaxAgeMs` | `adsl::kFixMaxAgeMs` = 500 | milliseconds | MaxAge |
| `kNavigationInHandEarlyMs` | -1000000 | milliseconds | - |
| `kRedrawLeadMs` | `static_cast<int>((PoliteAccess::kCcaLeadUs + 999) / 1000)` | milliseconds | - |
| `kFixAgeAllowanceMs` | `static_cast<int32_t>(kAirTimeMs) + kCompletionAllowanceMs` | milliseconds | - |
| `kNoTxHoldMs` | 10000 (10 s) | milliseconds | Hold |
| `kVerdictSettleMs` | 10000 (10 s) | milliseconds | Settle |
| `kPositionsHeldCeilingMs` | 5000 (5 s) | milliseconds | Ceiling |

## `firmware/core/traffic`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kLevelDampingSamples` | 4 | samples | Damping |
| `kUnknownTargetSpeedMps` | 30 | metres per second | - |
| `kAlertMaxAgeMs` | 5000 (5 s) | milliseconds | MaxAge |
| `kRenotifyFloorMs` | 2000 (2 s) | milliseconds | Floor |
| `kGroundRenotifyFloorMs` | 60000 (1 min) | milliseconds | Floor |
| `kBearinglessForgetS` | 30 | seconds | Forget |
| `kCallsignForgetS` | 600 | seconds | Forget |
| `kRangeM` | 1000 | metres | - |
| `kVerticalM` | 100 | metres | - |
| `kDriftM` | 60 | metres | - |
| `kVerticalDriftM` | 30 | metres | - |
| `kTogetherHoldMs` | 6000 (6 s) | milliseconds | Hold |
| `kBreakFixes` | 2 | fixes | Fixes |
| `kClosingMps` | 3 | metres per second | - |
| `kClosingFixes` | 2 | fixes | Fixes |
| `kLiftoffWindowMs` | `kTogetherHoldMs` = 6000 (6 s) | milliseconds | Window |
| `kTargetForgetReports` | 6 | reports of the aircraft's own | Forget |
| `kReceptionAheadCeilingS` | 2 | seconds | Ceiling |
| `kAirborneTargetForgetS` | `kTargetForgetReports * adsl::kAirborneReportPeriodS` = 6 | seconds | Forget |
| `kGroundTargetForgetS` | `kTargetForgetReports * adsl::kGroundReportPeriodS` = 60 | seconds | Forget |
| `kPlausibleRangeCeilingM` | 30000 | metres | Ceiling |
| `kAdsbRangeCeilingM` | `adsb::kCprRangeCeilingM` = 333360 | metres | Ceiling |
| `kRelayedRangeCeilingM` | `kAdsbRangeCeilingM` = 333360 | metres | Ceiling |
| `kAdvisoryAltitudeM` | 300 | metres | - |
| `kAdvisoryDistanceM` | 3000 | metres | - |
| `kBearinglessAltitudeM` | 610 | metres | - |
| `kRelayNormalRadiusM` | 30000 | metres | - |
| `kRelayNormalCeilingM` | 3000 | metres | Ceiling |
| `kRelayWideRadiusM` | 100000 | metres | - |
| `kRelayWideCeilingM` | 10000 | metres | Ceiling |
| `kTurnMaxAgeMs` | 3000 (3 s) | milliseconds | MaxAge |
| `kStatusForgetS` | `3 * adsl::kStatusPeriodS` = 60 | seconds | Forget |

## `firmware/core/uplink`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kResendPeriodMs` | 2000 (2 s) | milliseconds | Period |
| `kCallsignResendPeriodMs` | 60000 (1 min) | milliseconds | Period |

## `firmware/products/common`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAnswerSettleMs` | 1000 (1 s) | milliseconds | Settle |
| `kMostRecords` | 2 | records | - |

## `firmware/products/common/services`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kRecordPeriodMs` | `adsb::kHeightDifferenceMaxAgeMs` = 10000 (10 s) | milliseconds | Period |
| `kBudgetWindowMs` | 1000 (1 s) | milliseconds | Window |
| `kBudgetCeilingRecords` | `static_cast<uint32_t>(kAircraft) * kBudgetWindowMs / kRecordPeriodMs` | records | Ceiling |
| `kPublishPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kDrainCeilingRecords` | 16 | records | Ceiling |
| `kRotationRecords` | 3 | records | - |
| `kAdvertiseRetryPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kPromptCeilingMs` | `30u * 1000u` = 30000 (30 s) | milliseconds | Ceiling |
| `kUploadWindowMs` | `10u * 60u * 1000u` = 600000 (10 min) | milliseconds | Window |
| `kMovingTargetRedrawPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kTargetRefreshCeilingMs` | `traffic::kAlertMaxAgeMs` = 5000 (5 s) | milliseconds | Ceiling |
| `kPassDeferralCeilingMs` | 100 | milliseconds | Ceiling |
| `kWholeSecondWaitMs` | `gnss::kSolutionLatencyCeilingMs` = 250 | milliseconds | - |
| `kPassGapFloorMs` | 500 | milliseconds | Floor |
| `kBarometerClimbWindowMs` | 1000 (1 s) | milliseconds | Window |
| `kGnssClimbWindowMs` | 2000 (2 s) | milliseconds | Window |
| `kBarometerMaxAgeMs` | `3 * boards::kBarometerPublishPeriodMs` | milliseconds | MaxAge |
| `kClimbMaxAgeMs` | `kBarometerMaxAgeMs` | milliseconds | MaxAge |
| `kBarometerRecordFloorMs` | 875 | milliseconds | Floor |
| `kPpsRecordPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kMotionRecordPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kDieStaleMs` | 30000 (30 s) | milliseconds | Stale |
| `kRecordPeriodMs` | `power::kBatteryPeriodMs` = 1000 (1 s) | milliseconds | Period |
| `kDutyRecordPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kDiePeriodMs` | 10000 (10 s) | milliseconds | Period |

## `firmware/products/skyblip_bravo`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kBearinglessUpdateFloorMs` | 1000 (1 s) | milliseconds | Floor |
| `kBearinglessRefreshPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kFlashPassCeilingMs` | `events::kAdsbQueueDrainWindowMs / 2` = 50 | milliseconds | Ceiling |
| `kClaimMaxAgeMs` | 4000 (4 s) | milliseconds | MaxAge |
| `kPositionMaxAgeMs` | 3000 (3 s) | milliseconds | MaxAge |
| `kTargetUpdateFloorMs` | 500 | milliseconds | Floor |
| `kLeadHoldMs` | 10000 (10 s) | milliseconds | Hold |
| `kLeadHoldSamples` | 10 | samples | Hold |
| `kEmitterMaxAgeMs` | 5000 (5 s) | milliseconds | MaxAge |
| `kRequestWindowMs` | 30000 (30 s) | milliseconds | Window |
| `kOfferWindowMs` | 30000 (30 s) | milliseconds | Window |
| `kReceiverParkCeilingMs` | `(parts::lr2021::kCommandBusyCeilingUs + parts::lr2021::kBootBusyCeilingUs + parts::lr2021::kSleepSettleUs) / 1000` | milliseconds | Ceiling |
| `kTransponderForgetMs` | 30000 (30 s) | milliseconds | Forget |
| `kAltitudeMaxAgeMs` | `kTransponderForgetMs` = 30000 (30 s) | milliseconds | MaxAge |
| `kBearinglessSettleMs` | 5000 (5 s) | milliseconds | Settle |

## `firmware/products/skyblip_bravo/services`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kRecordPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kHealthPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kAcceptanceWindowMs` | 60000 (1 min) | milliseconds | Window |
| `kCallMaxAgeMs` | 3000 (3 s) | milliseconds | MaxAge |

## `firmware/products/skyblip_go`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kLeadHoldMs` | 10000 (10 s) | milliseconds | Hold |
| `kLeadHoldSamples` | 10 | samples | Hold |
| `kEmitterMaxAgeMs` | 25000 (25 s) | milliseconds | MaxAge |
| `kRefusalParkCeilingMs` | 6000 (6 s) | milliseconds | Ceiling |
| `kRadioParkCeilingMs` | 2000 (2 s) | milliseconds | Ceiling |
| `kBlobVersionBeforeModeS` | 16 | seconds | - |
| `kPayloadBeforeModeS` | 40 | seconds | - |

## `firmware/products/skyblip_go/input`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kLongTouchHoldMs` | 1000 (1 s) | milliseconds | Hold |

## `firmware/products/skyblip_go/pages`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAskCeilingMs` | `common::kPromptCeilingMs` = 30000 (30 s) | milliseconds | Ceiling |
| `kLevelFlightMg` | `flight::kLevelFlightMg` = 1000 | thousandths of g | - |
| `kIdleReturnHoldMs` | 60000 (1 min) | milliseconds | Hold |
| `kClimbFigureStepFpm` | 10 | feet per minute | - |
| `kUptimeClockWrapS` | 10000 | seconds | - |
| `kLevelM` | 60 | metres | - |
| `kLeaderStepS` | 5 | seconds | - |
| `kVsiFullScaleFpm` | 2000 | feet per minute | - |
| `kVsiKneeFpm` | 1000 | feet per minute | - |
| `kVsiMarkFpm` | 500 | feet per minute | - |
| `kStandardRateDps` | 3 | degrees per second | - |
| `kElapsedCeilingS` | `9 * 60 + 59` = 599 | seconds | Ceiling |

## `firmware/products/skyblip_go/services`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kClaimPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kConnectCeilingMs` | 10000 (10 s) | milliseconds | Ceiling |
| `kAnswerCeilingMs` | 30000 (30 s) | milliseconds | Ceiling |
| `kPairingScanWindowUs` | 30000 (30 ms) | microseconds | Window |
| `kPairingScanPeriodUs` | 60000 (60 ms) | microseconds | Period |
| `kReconnectScanWindowUs` | 11250 (11.25 ms) | microseconds | Window |
| `kReconnectScanPeriodUs` | 1280000 (1280 ms) | microseconds | Period |
| `kHealthPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kHealthMaxAgeMs` | `3 * kHealthPeriodMs` = 3000 (3 s) | milliseconds | MaxAge |
| `kBootSettleMs` | `kConnectCeilingMs` = 10000 (10 s) | milliseconds | Settle |
| `kAheadCeilingMs` | 1000 (1 s) | milliseconds | Ceiling |
| `kFarewellCeilingMs` | 2000 (2 s) | milliseconds | Ceiling |
| `kTxOutcomeMaxAgeMs` | 250 | milliseconds | MaxAge |
| `kRadioAnswerMaxAgeMs` | 3000 (3 s) | milliseconds | MaxAge |
| `kRadioRefusalSamples` | 2 | samples | Samples |
| `kClimbAwaitMaxAgeMs` | 500 | milliseconds | MaxAge |
| `kKeyToDoneUs` | `uint64_t{timing::kKeyToDoneMs} * 1000` | microseconds | - |
| `kRenderPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kPresentFloorMs` | 1000 (1 s) | milliseconds | Floor |
| `kRedriveAfterChangeMs` | 10000 (10 s) | milliseconds | - |
| `kRailsHoldMs` | 5000 (5 s) | milliseconds | Hold |
| `kLockedRedrawWindowStartMs` | 600 | milliseconds | Window |
| `kLockedRedrawWindowEndMs` | 800 | milliseconds | Window |
| `kRecordPeriodMs` | `kRenderPeriodMs` = 1000 (1 s) | milliseconds | Period |
| `kRestedPeriodPartials` | 5 | partial refreshes | Period |
| `kRestedPauseMs` | 5000 (5 s) | milliseconds | - |
| `kPartialPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kSplitRailsSettleMs` | 100 | milliseconds | Settle |
| `kHoldCeilingMs` | `10 * 60 * 1000` = 600000 (10 min) | milliseconds | Ceiling |

## `firmware/products/skypost`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kPassPeriodMs` | 5 | milliseconds | Period |
| `kPassFloorMs` | 1 | milliseconds | Floor |
| `kRebootSettleMs` | 500 | milliseconds | Settle |

## `firmware/products/skypost/services`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kBarometerStaleCeilingMs` | 5000 (5 s) | milliseconds | Ceiling |
| `kMetarRefreshPeriodMs` | 600000 (10 min) | milliseconds | Period |
| `kMetarRetryPeriodMs` | 60000 (1 min) | milliseconds | Period |
| `kMetarStaleCeilingMs` | 5400000 (90 min) | milliseconds | Ceiling |
| `kMetarObservationStaleCeilingS` | 7200 | seconds | Ceiling |
| `kMetarMoveCeilingM` | 5000 | metres | Ceiling |
| `kKeepalivePeriodMs` | 600000 (10 min) | milliseconds | Period |
| `kReconnectPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kSilenceCeilingMs` | 60000 (1 min) | milliseconds | Ceiling |
| `kFilterMoveCeilingM` | 1000 | metres | Ceiling |
| `kAdsbFiPeriodMs` | 5000 (5 s) | milliseconds | Period |
| `kAdsbFiAnswerCeilingMs` | 10000 (10 s) | milliseconds | Ceiling |
| `kAdsbFiLiveCeilingMs` | 15000 (15 s) | milliseconds | Ceiling |
| `kListRefreshPeriodMs` | 86400000 (1440 min) | milliseconds | Period |
| `kListRetryPeriodMs` | 60000 (1 min) | milliseconds | Period |
| `kCallsignQueryFloorMs` | 2000 (2 s) | milliseconds | Floor |
| `kCallsignQueryRetryPeriodMs` | 30000 (30 s) | milliseconds | Period |
| `kUtcCarryMaxAgeUs` | `uint64_t{timing::kPpsHoldoverMs} * 1000` | microseconds | MaxAge |
| `kFixStaleMs` | 5000 (5 s) | milliseconds | Stale |
| `kPromptCeilingMs` | `common::kPromptCeilingMs` = 30000 (30 s) | milliseconds | Ceiling |
| `kUploadWindowMs` | 600000 (10 min) | milliseconds | Window |
| `kAdvertiseRetryPeriodMs` | 2000 (2 s) | milliseconds | Period |
| `kReadPeriodMs` | `power::kBatteryPeriodMs` = 1000 (1 s) | milliseconds | Period |
| `kScreenDimSettleMs` | 120000 (2 min) | milliseconds | Settle |
| `kScreenSleepSettleMs` | 600000 (10 min) | milliseconds | Settle |
| `kRedrawPeriodMs` | 1000 (1 s) | milliseconds | Period |
| `kUpdateCheckPeriodMs` | 21600000 (360 min) | milliseconds | Period |
| `kUpdateRetryPeriodMs` | 600000 (10 min) | milliseconds | Period |
| `kIdleBeforeInstallMs` | 900000 (15 min) | milliseconds | - |
| `kConfirmCeilingMs` | 600000 (10 min) | milliseconds | Ceiling |
| `kFullAirMs` | `(adsl::kUplinkBurstUs + 999) / 1000` | milliseconds | - |
| `kBackoffUnitUs` | 1000 (1 ms) | microseconds | - |
| `kRadioRetryPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kCallsignBurstPeriodMs` | 10000 (10 s) | milliseconds | Period |
| `kFirstJitterUs` | 10000 (10 ms) | microseconds | - |
| `kArmFloorUs` | 8000 (8 ms) | microseconds | Floor |
| `kArmCeilingUs` | 25000 (25 ms) | microseconds | Ceiling |
| `kDwellLeadUs` | 3000 (3 ms) | microseconds | - |
| `kDwellTailUs` | 5000 (5 ms) | microseconds | - |
| `kKeyLatenessUs` | 2000 (2 ms) | microseconds | - |
| `kReportCeilingUs` | 50000 (50 ms) | microseconds | Ceiling |
| `kAgeSamples` | 64 | samples | Samples |

## `firmware/protocols/adsb`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kUnknownRangeM` | `INT32_MAX` | metres | - |
| `kAirbornePairMaxAgeMs` | 10000 (10 s) | milliseconds | MaxAge |
| `kSlowSurfacePairMaxAgeMs` | 50000 (50 s) | milliseconds | MaxAge |
| `kSurfacePairMaxAgeMs` | 25000 (25 s) | milliseconds | MaxAge |
| `kTrackPositionMaxAgeMs` | 120000 (2 min) | milliseconds | MaxAge |
| `kTrackJumpWindowMs` | 30000 (30 s) | milliseconds | Window |
| `kAirborneJumpCeilingM` | `6 * 1852` = 11112 | metres | Ceiling |
| `kTransitionJumpCeilingM` | `5 * 1852 / 2` = 4630 | metres | Ceiling |
| `kSurfaceJumpCeilingM` | `3 * 1852 / 4` = 1389 | metres | Ceiling |
| `kCprRangeCeilingM` | `180 * 1852` = 333360 | metres | Ceiling |
| `kHeightDifferenceMaxAgeMs` | 10000 (10 s) | milliseconds | MaxAge |
| `kAdsbAircraftForgetMs` | 250000 (4.16667 min) | milliseconds | Forget |
| `kClimbStepFpm` | 64 | feet per minute | - |

## `firmware/protocols/adsbfi`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kClimbCeilingFpm` | 100000 | feet per minute | Ceiling |
| `kUtcCeilingMs` | `int64_t{UINT32_MAX} * 1000` | milliseconds | Ceiling |

## `firmware/protocols/adsl`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAirborneReportPeriodS` | 1 | seconds | Period |
| `kGroundReportPeriodS` | 10 | seconds | Period |
| `kForceAfterAttemptUs` | 3000000 (3000 ms) | microseconds | - |
| `kSilenceAfterForceUs` | 2000000 (2000 ms) | microseconds | - |
| `kCycleMs` | `static_cast<int64_t>(kTimestampCycleS) * 1000` | milliseconds | - |
| `kAltitudeOffsetM` | 320 | metres | - |
| `kTimestampCycleS` | 15 | seconds | - |
| `kTimestampQuarterMs` | 250 | milliseconds | - |
| `kCloseHorizontalM` | 1000 | metres | - |
| `kCloseVerticalM` | 800 | metres | - |
| `kCloseTcpaS` | 30 | seconds | - |
| `kUplinkSlotStartMs` | 200 | milliseconds | - |
| `kUplinkSlotEndMs` | 450 | milliseconds | - |
| `kDirectStartMs` | 450 | milliseconds | - |
| `kDirectEndMs` | 1000 (1 s) | milliseconds | - |
| `kAirTimeMs` | 5 | milliseconds | - |
| `kFixMaxAgeMs` | 500 | milliseconds | MaxAge |
| `kStatusPeriodS` | 20 | seconds | Period |
| `kCycleMs` | `int64_t{kTimestampCycleS} * 1000` | milliseconds | - |
| `kUplinkBurstUs` | `kUplinkBurstBits * 1000000u / kUplinkChipRateBps` | microseconds | - |
| `kUplinkRecordMaxAgeMs` | 10000 (10 s) | milliseconds | MaxAge |

## `firmware/protocols/alptas`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kAltitudeOffsetM` | 1000 | metres | - |
| `kKeyWindowS` | 18 | seconds | Window |

## `firmware/protocols/common`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kDutyCycleWindowMs` | 3600000 (60 min) | milliseconds | Window |
| `kCcaIntervalFloorUs` | 160 | microseconds | Floor |
| `kDeferralFloorUs` | `kCcaIntervalFloorUs` = 160 | microseconds | Floor |
| `kDeadTimeCeilingUs` | 5000 (5 ms) | microseconds | Ceiling |
| `kTransmissionCeilingMs` | 1000 (1 s) | milliseconds | Ceiling |
| `kDialogueCeilingMs` | 4000 (4 s) | milliseconds | Ceiling |
| `kCumulativeOnCeilingMs` | 100000 (1.66667 min) | milliseconds | Ceiling |
| `kCumulativeOnWindowMs` | 3600000 (60 min) | milliseconds | Window |
| `kSameFrequencyOffFloorMs` | 100 | milliseconds | Floor |

## `firmware/runtime`

| Constant | Value | Unit | Mechanism |
|---|---|---|---|
| `kServicePassCeilingMs` | 10 | milliseconds | Ceiling |
| `kServiceRestCeilingMs` | 1000 (1 s) | milliseconds | Ceiling |
| `kServicePassFloorMs` | 2 | milliseconds | Floor |
| `kServiceSilenceCeilingMs` | 5000 (5 s) | milliseconds | Ceiling |
| `kRadioRxSilenceCeilingMs` | 30000 (30 s) | milliseconds | Ceiling |

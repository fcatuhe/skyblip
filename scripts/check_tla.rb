#!/usr/bin/env ruby
require "digest"
require "etc"
require "fileutils"
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_tla.rb [--cache-dir DIR] CHECKER FOLDER..."
ROOT = File.expand_path("..", __dir__)
EXCLUDED_SUBDIRS = [ "conform" ].freeze
EXPECTED = {
  "firmware/test/tla/Aboard.cfg" => [ "Aboard.tla", :holds, 17411 ],
  "firmware/test/tla/AboardGlass.cfg" => [ "AboardGlass.tla", :holds, 1388295 ],
  "firmware/test/tla/AboardGlassAsWas.cfg" => [ "AboardGlass.tla", :breaks, "OnlyWhatWasShown" ],
  "firmware/test/tla/AboardHold.cfg" => [ "AboardHold.tla", :holds, 73732 ],
  "firmware/test/tla/AdsbTrack.cfg" => [ "AdsbTrack.tla", :holds, 50458 ],
  "firmware/test/tla/AdsbTrackAsWas.cfg" => [ "AdsbTrack.tla", :breaks, "ConfirmedIsTrue" ],
  "firmware/test/tla/AdslMediaAccess.cfg" => [ "AdslMediaAccess.tla", :holds, 1496170 ],
  "firmware/test/tla/AdslMediaAccessAirborne.cfg" => [ "AdslMediaAccess.tla", :holds, 6005 ],
  "firmware/test/tla/AdslMediaAccessNoCut.cfg" => [ "AdslMediaAccess.tla", :breaks, "InsideTheSlot" ],
  "firmware/test/tla/AdslMediaAccessNoSilent.cfg" => [ "AdslMediaAccess.tla", :breaks, "QuietAfterForce" ],
  "firmware/test/tla/AdslMediaAccessNoTurn.cfg" => [ "AdslMediaAccess.tla", :breaks, "GroundTurnGetsThrough" ],
  "firmware/test/tla/AdslMediaAccessNoWithdraw.cfg" => [ "AdslMediaAccess.tla", :breaks, "QuietAfterForce" ],
  "firmware/test/tla/AdslMediaAccessSbQ4.cfg" => [ "AdslMediaAccess.tla", :breaks, "GroundTurnGetsThrough" ],
  "firmware/test/tla/AdslMediaAccessWindowB.cfg" => [ "AdslMediaAccess.tla", :holds, 98952 ],
  "firmware/test/tla/AdslSchedule.cfg" => [ "AdslSchedule.tla", :holds, 180499 ],
  "firmware/test/tla/AdslScheduleNoEarlier.cfg" => [ "AdslSchedule.tla", :breaks, "OneBurstPerDwell" ],
  "firmware/test/tla/AdslScheduleNoScheduled.cfg" => [ "AdslSchedule.tla", :breaks, "OneBurstPerDwell" ],
  "firmware/test/tla/AdslScheduleOddRetry.cfg" => [ "AdslSchedule.tla", :breaks, "OneBurstPerDwell" ],
  "firmware/test/tla/AdslScheduleSbQ5.cfg" => [ "AdslSchedule.tla", :breaks, "Alternates" ],
  "firmware/test/tla/AdslScheduleTenSeconds.cfg" => [ "AdslSchedule.tla", :breaks, "Alternates" ],
  "firmware/test/tla/AdslScheduleUnnamed.cfg" => [ "AdslSchedule.tla", :holds, 44402 ],
  "firmware/test/tla/AdslSoftVersioning.cfg" => [ "AdslSoftVersioning.tla", :holds, 650043 ],
  "firmware/test/tla/AdslSoftVersioningNoAgeRevision.cfg" => [ "AdslSoftVersioning.tla", :breaks, "ReadableByEveryCloseClient" ],
  "firmware/test/tla/AdslSoftVersioningNoHold.cfg" => [ "AdslSoftVersioning.tla", :breaks, "ReadableByEveryCloseClient" ],
  "firmware/test/tla/AdslSoftVersioningNoReread.cfg" => [ "AdslSoftVersioning.tla", :breaks, "ReadableByEveryCloseClient" ],
  "firmware/test/tla/AdslSoftVersioningStatusForgottenFirst.cfg" => [ "AdslSoftVersioning.tla", :holds, 687168 ],
  "firmware/test/tla/AircraftMenu.cfg" => [ "AircraftMenu.tla", :holds, 4696 ],
  "firmware/test/tla/AircraftMenuNoPinned.cfg" => [ "AircraftMenu.tla", :breaks, "MenuHitsWhatItShows" ],
  "firmware/test/tla/AircraftNotices.cfg" => [ "AircraftNotices.tla", :holds, 18192 ],
  "firmware/test/tla/AircraftNoticesAsWas.cfg" => [ "AircraftNotices.tla", :breaks, "NoticeNeverOverwrites" ],
  "firmware/test/tla/AircraftNoticesFlarm.cfg" => [ "AircraftNotices.tla", :holds, 29830 ],
  "firmware/test/tla/AircraftNoticesNoCallsign.cfg" => [ "AircraftNotices.tla", :breaks, "NoticeNeverOverwrites" ],
  "firmware/test/tla/AircraftNoticesNoOldest.cfg" => [ "AircraftNotices.tla", :breaks, "ReplaceSparesInUse" ],
  "firmware/test/tla/AircraftNoticesNoOnGlass.cfg" => [ "AircraftNotices.tla", :breaks, "NoticeDoesWhatItSays" ],
  "firmware/test/tla/AircraftNoticesNoReplace.cfg" => [ "AircraftNotices.tla", :breaks, "FullIsNoDeadEnd" ],
  "firmware/test/tla/AircraftNoticesNoTransponder.cfg" => [ "AircraftNotices.tla", :breaks, "TransponderDecides" ],
  "firmware/test/tla/AircraftSets.cfg" => [ "AircraftSets.tla", :holds, 14031 ],
  "firmware/test/tla/AircraftSetsAsWas.cfg" => [ "AircraftSets.tla", :breaks, "SetsHitWhatWasSeen" ],
  "firmware/test/tla/AircraftSetsNoNameUse.cfg" => [ "AircraftSets.tla", :breaks, "ConfirmShowsChange" ],
  "firmware/test/tla/AircraftSetsNoRevision.cfg" => [ "AircraftSets.tla", :breaks, "SetsHitWhatWasSeen" ],
  "firmware/test/tla/AircraftSetsNoShift.cfg" => [ "AircraftSets.tla", :breaks, "InUseExists" ],
  "firmware/test/tla/AircraftSetsNoTaken.cfg" => [ "AircraftSets.tla", :breaks, "AddressesUnique" ],
  "firmware/test/tla/AircraftSetsThree.cfg" => [ "AircraftSets.tla", :holds, 197488 ],
  "firmware/test/tla/AlptasVerdict.cfg" => [ "AlptasVerdict.tla", :holds, 239392 ],
  "firmware/test/tla/AlptasVerdictAsWas.cfg" => [ "AlptasVerdict.tla", :breaks, "UnknownNamedAsType" ],
  "firmware/test/tla/AlptasVerdictNoKeySearch.cfg" => [ "AlptasVerdict.tla", :breaks, "KeyNamesOffset" ],
  "firmware/test/tla/AlptasVerdictNoRangeGate.cfg" => [ "AlptasVerdict.tla", :breaks, "ReadOnlyWhenKeyed" ],
  "firmware/test/tla/AlptasVerdictNoRetry.cfg" => [ "AlptasVerdict.tla", :breaks, "ReadWhenKeyed" ],
  "firmware/test/tla/AlptasVerdictNoSubtype.cfg" => [ "AlptasVerdict.tla", :breaks, "UnknownNamedAsType" ],
  "firmware/test/tla/AlptasVerdictNoUnratedWindow.cfg" => [ "AlptasVerdict.tla", :breaks, "ReadWhenKeyed" ],
  "firmware/test/tla/AlptasVerdictNoVersion.cfg" => [ "AlptasVerdict.tla", :breaks, "UnknownNamedAsType" ],
  "firmware/test/tla/AlptasVerdictRatedSearch.cfg" => [ "AlptasVerdict.tla", :breaks, "KeyOnlyWhenOffset" ],
  "firmware/test/tla/AlptasVerdictSubtypeAfterKey.cfg" => [ "AlptasVerdict.tla", :breaks, "UnknownNamedAsType" ],
  "firmware/test/tla/AlptasVerdictVersionAfterKey.cfg" => [ "AlptasVerdict.tla", :breaks, "UnknownNamedAsType" ],
  "firmware/test/tla/AlptasVerdictWholeByte.cfg" => [ "AlptasVerdict.tla", :breaks, "KnownNeverType" ],
  "firmware/test/tla/Bearingless.cfg" => [ "Bearingless.tla", :holds, 752976 ],
  "firmware/test/tla/BearinglessAsWas.cfg" => [ "Bearingless.tla", :breaks, "ShownWhileHeard" ],
  "firmware/test/tla/BearinglessEviction.cfg" => [ "BearinglessEviction.tla", :holds, 342 ],
  "firmware/test/tla/BearinglessEvictionAsWas.cfg" => [ "BearinglessEviction.tla", :breaks, "LiveNeverEvictedByExpired" ],
  "firmware/test/tla/BearinglessEvictionNoReject.cfg" => [ "BearinglessEviction.tla", :breaks, "NoExpiredAdmitted" ],
  "firmware/test/tla/BearinglessEvictionNoReuse.cfg" => [ "BearinglessEviction.tla", :breaks, "LiveNeverEvictedOverExpired" ],
  "firmware/test/tla/BearinglessNoGoDedup.cfg" => [ "Bearingless.tla", :breaks, "NeverTwice" ],
  "firmware/test/tla/BearinglessNoOwnFilter.cfg" => [ "Bearingless.tla", :breaks, "NeverOwn" ],
  "firmware/test/tla/BearinglessNoRefresh.cfg" => [ "Bearingless.tla", :breaks, "ShownWhileHeard" ],
  "firmware/test/tla/BearinglessNoSettle.cfg" => [ "Bearingless.tla", :breaks, "NoFlash" ],
  "firmware/test/tla/BearinglessRefreshBySend.cfg" => [ "Bearingless.tla", :breaks, "ShownWhileHeard" ],
  "firmware/test/tla/BearinglessSync.cfg" => [ "BearinglessSync.tla", :holds, 4753276 ],
  "firmware/test/tla/BearinglessSyncAsWas.cfg" => [ "BearinglessSync.tla", :breaks, "ClosestHeld" ],
  "firmware/test/tla/BearinglessSyncDrops.cfg" => [ "BearinglessSync.tla", :breaks, "GoHoldsSent" ],
  "firmware/test/tla/BravoAddress.cfg" => [ "BravoAddress.tla", :holds, 60 ],
  "firmware/test/tla/BravoAddressNoClear.cfg" => [ "BravoAddress.tla", :breaks, "BravoFollows" ],
  "firmware/test/tla/BravoAddressNoDown.cfg" => [ "BravoAddress.tla", :breaks, "WarningFollows" ],
  "firmware/test/tla/BravoButton.cfg" => [ "BravoButton.tla", :holds, 5328768 ],
  "firmware/test/tla/BravoButtonAlarmAsWas.cfg" => [ "BravoButton.tla", :breaks, "AlarmPressDismisses" ],
  "firmware/test/tla/BravoButtonPairingAsWas.cfg" => [ "BravoButton.tla", :breaks, "PressAnswersArmedGo" ],
  "firmware/test/tla/BravoButtonPromptAsWas.cfg" => [ "BravoButton.tla", :breaks, "PressAcceptsShownPrompt" ],
  "firmware/test/tla/BravoGlass.cfg" => [ "BravoGlass.tla", :holds, 926464 ],
  "firmware/test/tla/BravoGlassAsWas.cfg" => [ "BravoGlass.tla", :breaks, "UrgentOnGlass" ],
  "firmware/test/tla/BravoGlassNoFrame.cfg" => [ "BravoGlass.tla", :breaks, "NeverReadsAsALabel" ],
  "firmware/test/tla/BravoGlassNoHeard.cfg" => [ "BravoGlass.tla", :breaks, "ConnectedMeansHeard" ],
  "firmware/test/tla/BravoGlassNoOneLine.cfg" => [ "BravoGlass.tla", :breaks, "UrgentOnGlass" ],
  "firmware/test/tla/BravoGlassNoRefusal.cfg" => [ "BravoGlass.tla", :breaks, "RefusalNamed" ],
  "firmware/test/tla/CaptureRotation.cfg" => [ "CaptureRotation.tla", :holds, 12895 ],
  "firmware/test/tla/CaptureRotationAsWas.cfg" => [ "CaptureRotation.tla", :breaks, "RotationMarked" ],
  "firmware/test/tla/CaptureRotationCloseAsWas.cfg" => [ "CaptureRotation.tla", :breaks, "ClosedAnnounced" ],
  "firmware/test/tla/CaptureRotationDisarmAsWas.cfg" => [ "CaptureRotation.tla", :breaks, "NoDisarmedSpareEvict" ],
  "firmware/test/tla/CaptureRotationTailAsWas.cfg" => [ "CaptureRotation.tla", :breaks, "RefusalWritesGapAndEnd" ],
  "firmware/test/tla/ChargeLamp.cfg" => [ "ChargeLamp.tla", :holds, 3254 ],
  "firmware/test/tla/ChargeLampCableMode.cfg" => [ "ChargeLamp.tla", :holds, 10520 ],
  "firmware/test/tla/ChargeLampGo.cfg" => [ "ChargeLamp.tla", :holds, 702 ],
  "firmware/test/tla/ChargeLampGoAsWas.cfg" => [ "ChargeLamp.tla", :breaks, "WarnedBeforeCableOff" ],
  "firmware/test/tla/ChargeLampGoCableMode.cfg" => [ "ChargeLamp.tla", :holds, 2456 ],
  "firmware/test/tla/ChargeLampNoAloft.cfg" => [ "ChargeLamp.tla", :breaks, "NeverOffForTheCableAloft" ],
  "firmware/test/tla/ChargeLampNoArm.cfg" => [ "ChargeLamp.tla", :breaks, "NeverOffForACableNeverSeen" ],
  "firmware/test/tla/ChargeLampNoLamp.cfg" => [ "ChargeLamp.tla", :breaks, "WarnedBeforeCableOff" ],
  "firmware/test/tla/ChargeLampNoRecheck.cfg" => [ "ChargeLamp.tla", :breaks, "NoSilentCharge" ],
  "firmware/test/tla/ChargeLampNoResettle.cfg" => [ "ChargeLamp.tla", :breaks, "NoSilentCharge" ],
  "firmware/test/tla/ChargeLampNoSettle.cfg" => [ "ChargeLamp.tla", :breaks, "NoSilentCharge" ],
  "firmware/test/tla/ChargeLampNoUnderway.cfg" => [ "ChargeLamp.tla", :breaks, "RunsOnlyWhenWanted" ],
  "firmware/test/tla/ConfigSessionBackpressure.cfg" => [ "ConfigSession.tla", :holds, 127438 ],
  "firmware/test/tla/ConfigSessionBackpressureAsWas.cfg" => [ "ConfigSession.tla", :breaks, "NoVerdictLostToBackpressure" ],
  "firmware/test/tla/ConfigSessionCancelPrompt.cfg" => [ "ConfigSession.tla", :holds, 249390 ],
  "firmware/test/tla/ConfigSessionCancelPromptAsWas.cfg" => [ "ConfigSession.tla", :breaks, "NoFinishedImageDropped" ],
  "firmware/test/tla/ConfigSessionImage.cfg" => [ "ConfigSession.tla", :holds, 197120 ],
  "firmware/test/tla/ConfigSessionImageAsWas.cfg" => [ "ConfigSession.tla", :breaks, "NoFinishedImageDropped" ],
  "firmware/test/tla/ConfigSessionLiveFinish.cfg" => [ "ConfigSession.tla", :holds, 204642 ],
  "firmware/test/tla/ConfigSessionLiveFinishAsWas.cfg" => [ "ConfigSession.tla", :breaks, "NoFinishedImageDropped" ],
  "firmware/test/tla/ConfigSessionLockout.cfg" => [ "ConfigSession.tla", :holds, 249390 ],
  "firmware/test/tla/ConfigSessionLockoutAsWas.cfg" => [ "ConfigSession.tla", :breaks, "RefusedPeerCannotPrompt" ],
  "firmware/test/tla/ConfigSessionTrust.cfg" => [ "ConfigSession.tla", :holds, 620413 ],
  "firmware/test/tla/ConfigSessionTrustAsWas.cfg" => [ "ConfigSession.tla", :breaks, "TrustOnlyAsShown" ],
  "firmware/test/tla/ConfigSessionUsbBleAsWas.cfg" => [ "ConfigSession.tla", :breaks, "BleAlwaysNeedsButtonOrTrust" ],
  "firmware/test/tla/ConfigSessionUsbDestructiveAsWas.cfg" => [ "ConfigSession.tla", :breaks, "DestructiveNeedsButton" ],
  "firmware/test/tla/ConfigSessionUsbEnrollsAsWas.cfg" => [ "ConfigSession.tla", :breaks, "UsbNeverEnrollsBrowser" ],
  "firmware/test/tla/ConfigSessionUsbGround.cfg" => [ "ConfigSession.tla", :holds, 1573158 ],
  "firmware/test/tla/CutoffLadder.cfg" => [ "CutoffLadder.tla", :holds, 602 ],
  "firmware/test/tla/CutoffLadderExternalAsWas.cfg" => [ "CutoffLadder.tla", :breaks, "ExternalPowerIsNormal" ],
  "firmware/test/tla/CutoffLadderGlitchAsWas.cfg" => [ "CutoffLadder.tla", :breaks, "CutoffNeedsConsecutiveSags" ],
  "firmware/test/tla/FlightLogSession.cfg" => [ "FlightLogSession.tla", :holds, 40065 ],
  "firmware/test/tla/FlightLogSessionAsWas.cfg" => [ "FlightLogSession.tla", :breaks, "FiledUnderOwnSession" ],
  "firmware/test/tla/FormationAlarm.cfg" => [ "FormationAlarm.tla", :holds, 24118 ],
  "firmware/test/tla/FormationAlarmAsWas.cfg" => [ "FormationAlarm.tla", :breaks, "SteadyCloserAnnouncedOnce" ],
  "firmware/test/tla/GoGlass.cfg" => [ "GoGlass.tla", :holds, 11340 ],
  "firmware/test/tla/GoGlassAsWas.cfg" => [ "GoGlass.tla", :breaks, "NoDuplicateGnssOnGlass" ],
  "firmware/test/tla/GoGlassNoPlainNoTx.cfg" => [ "GoGlass.tla", :breaks, "NoTxIsPlainNoTx" ],
  "firmware/test/tla/GoGlassNoStageWord.cfg" => [ "GoGlass.tla", :breaks, "SingleGnssWordInRing" ],
  "firmware/test/tla/InstallPark.cfg" => [ "InstallPark.tla", :holds, 248 ],
  "firmware/test/tla/InstallParkAsWas.cfg" => [ "InstallPark.tla", :breaks, "GlassParkedBeforeReboot" ],
  "firmware/test/tla/LevelAttribution.cfg" => [ "LevelAttribution.tla", :holds, 527 ],
  "firmware/test/tla/LevelAttributionCountFirst.cfg" => [ "LevelAttribution.tla", :breaks, "LevelIsItsFrames" ],
  "firmware/test/tla/LevelAttributionFifo.cfg" => [ "LevelAttribution.tla", :holds, 519 ],
  "firmware/test/tla/LevelAttributionNoNewest.cfg" => [ "LevelAttribution.tla", :breaks, "LevelIsItsFrames" ],
  "firmware/test/tla/LevelAttributionNoRecount.cfg" => [ "LevelAttribution.tla", :breaks, "LevelIsItsFrames" ],
  "firmware/test/tla/LevelAttributionStatusFirst.cfg" => [ "LevelAttribution.tla", :breaks, "LevelIsItsFrames" ],
  "firmware/test/tla/LevelAttributionUncounted.cfg" => [ "LevelAttribution.tla", :breaks, "LevelIsItsFrames" ],
  "firmware/test/tla/LogEraseVerdict.cfg" => [ "LogEraseVerdict.tla", :holds, 3257 ],
  "firmware/test/tla/LogEraseVerdictAsWas.cfg" => [ "LogEraseVerdict.tla", :breaks, "NoDroppedEraseVerdict" ],
  "firmware/test/tla/Lr2021Receiver.cfg" => [ "Lr2021Receiver.tla", :holds, 660 ],
  "firmware/test/tla/Lr2021ReceiverAsWas.cfg" => [ "Lr2021Receiver.tla", :breaks, "StandbyBounded" ],
  "firmware/test/tla/Lr2021ReceiverNoLadder.cfg" => [ "Lr2021Receiver.tla", :breaks, "DeafBounded" ],
  "firmware/test/tla/NightLamp.cfg" => [ "NightLamp.tla", :holds, 290174 ],
  "firmware/test/tla/NightLampAsWas.cfg" => [ "NightLamp.tla", :breaks, "BravoSignOffMatchesNight" ],
  "firmware/test/tla/NightLampNoSignOffLatch.cfg" => [ "NightLamp.tla", :breaks, "GoSignOffMatchesNight" ],
  "firmware/test/tla/NightLampNoTickReset.cfg" => [ "NightLamp.tla", :breaks, "UnpairedBravoIsBright" ],
  "firmware/test/tla/NoTxSign.cfg" => [ "NoTxSign.tla", :holds, 160 ],
  "firmware/test/tla/NoTxSignAsWas.cfg" => [ "NoTxSign.tla", :breaks, "NoTxFelt" ],
  "firmware/test/tla/PairVerdict.cfg" => [ "PairVerdict.tla", :holds, 1556 ],
  "firmware/test/tla/PairVerdictAsWas.cfg" => [ "PairVerdict.tla", :breaks, "NoDroppedPairVerdict" ],
  "firmware/test/tla/PanelDrive.cfg" => [ "PanelDrive.tla", :holds, 432 ],
  "firmware/test/tla/PanelDriveAsWas.cfg" => [ "PanelDrive.tla", :breaks, "RailsEventuallyRest" ],
  "firmware/test/tla/PeerCall.cfg" => [ "PeerCall.tla", :holds, 10832 ],
  "firmware/test/tla/PeerCallAsWas.cfg" => [ "PeerCall.tla", :breaks, "DismissOnlyPressed" ],
  "firmware/test/tla/PeerCallTwoAsWas.cfg" => [ "PeerCall.tla", :breaks, "DismissOnlyPressed" ],
  "firmware/test/tla/PeerHalfPin.cfg" => [ "PeerHalfPin.tla", :holds, 212 ],
  "firmware/test/tla/PeerHalfPinAsWas.cfg" => [ "PeerHalfPin.tla", :breaks, "HalfPinPairsCleanly" ],
  "firmware/test/tla/PeerHalfPinLossy.cfg" => [ "PeerHalfPin.tla", :holds, 2515 ],
  "firmware/test/tla/PeerHalfPinNoBravoArm.cfg" => [ "PeerHalfPin.tla", :breaks, "HalfPinPairsCleanly" ],
  "firmware/test/tla/PeerHalfPinNoGoConfirm.cfg" => [ "PeerHalfPin.tla", :breaks, "NoFalsePaired" ],
  "firmware/test/tla/PeerHalfPinNoReuse.cfg" => [ "PeerHalfPin.tla", :breaks, "HalfPinPairsCleanly" ],
  "firmware/test/tla/PeerLinkPair.cfg" => [ "PeerLinkPair.tla", :holds, 3058716 ],
  "firmware/test/tla/PeerLinkPairLiveness.cfg" => [ "PeerLinkPair.tla", :holds, 62389 ],
  "firmware/test/tla/PeerLinkPairRace.cfg" => [ "PeerLinkPair.tla", :breaks, "PinsWhatItHeard" ],
  "firmware/test/tla/PeerLinkPairSamePassAsWas.cfg" => [ "PeerLinkPair.tla", :breaks, "VerdictToItsRequest" ],
  "firmware/test/tla/PeerLinkPairSlot.cfg" => [ "PeerLinkPair.tla", :holds, 298362 ],
  "firmware/test/tla/PeerLinkPairSlotAsWas.cfg" => [ "PeerLinkPair.tla", :breaks, "PeerSlotHeld" ],
  "firmware/test/tla/PeerPairing.cfg" => [ "PeerPairing.tla", :holds, 81929 ],
  "firmware/test/tla/PeerPairingLossy.cfg" => [ "PeerPairing.tla", :breaks, "ConnectingIsReal" ],
  "firmware/test/tla/PeerPowerOffAloft.cfg" => [ "PeerPowerOff.tla", :holds, 1378 ],
  "firmware/test/tla/PeerPowerOffAloftAsWas.cfg" => [ "PeerPowerOff.tla", :breaks, "NoOffWhileAirborne" ],
  "firmware/test/tla/PeerPowerOffButton.cfg" => [ "PeerPowerOff.tla", :holds, 2873 ],
  "firmware/test/tla/PeerPowerOffCableGoneAsWas.cfg" => [ "PeerPowerOff.tla", :breaks, "CableKeepsOn" ],
  "firmware/test/tla/PeerPowerOffCableGoneSplit.cfg" => [ "PeerPowerOff.tla", :breaks, "NoCableReturnSplit" ],
  "firmware/test/tla/PeerPowerOffCableShared.cfg" => [ "PeerPowerOff.tla", :holds, 41315 ],
  "firmware/test/tla/PeerPowerOffMixedBravoCable.cfg" => [ "PeerPowerOff.tla", :holds, 3534 ],
  "firmware/test/tla/PeerPowerOffMixedGoCable.cfg" => [ "PeerPowerOff.tla", :holds, 3563 ],
  "firmware/test/tla/PeerPowerOffNoRetry.cfg" => [ "PeerPowerOff.tla", :breaks, "PairedOffReachesPeer" ],
  "firmware/test/tla/PowerLife.cfg" => [ "PowerLife.tla", :holds, 6641 ],
  "firmware/test/tla/PowerLifeAsWas.cfg" => [ "PowerLife.tla", :breaks, "CableKeepsOn" ],
  "firmware/test/tla/PowerLifeBravo.cfg" => [ "PowerLife.tla", :holds, 16534 ],
  "firmware/test/tla/PowerLifeBravoCable.cfg" => [ "PowerLife.tla", :holds, 11799 ],
  "firmware/test/tla/PowerLifeBravoCableAsWas.cfg" => [ "PowerLife.tla", :breaks, "CableKeepsOn" ],
  "firmware/test/tla/PowerLifeBravoFault.cfg" => [ "PowerLife.tla", :holds, 76623 ],
  "firmware/test/tla/PowerLifeGoButton.cfg" => [ "PowerLife.tla", :holds, 8580 ],
  "firmware/test/tla/PowerLifeGoButtonFault.cfg" => [ "PowerLife.tla", :holds, 38076 ],
  "firmware/test/tla/PowerLifeGoCableFault.cfg" => [ "PowerLife.tla", :breaks, "CableKeepsOn" ],
  "firmware/test/tla/PowerLifeGoCableWalkAsWas.cfg" => [ "PowerLife.tla", :breaks, "CableKeepsOn" ],
  "firmware/test/tla/PowerLifeRecovery.cfg" => [ "PowerLife.tla", :holds, 4565 ],
  "firmware/test/tla/PowerLifeRecoveryAsWas.cfg" => [ "PowerLife.tla", :breaks, "RecoveryButtonWakes" ],
  "firmware/test/tla/SixPackLevel.cfg" => [ "SixPackLevel.tla", :holds, 10694 ],
  "firmware/test/tla/SixPackLevelNoExpiry.cfg" => [ "SixPackLevel.tla", :breaks, "NoStaleLevel" ],
  "firmware/test/tla/SixPackLevelNoSecond.cfg" => [ "SixPackLevel.tla", :breaks, "NoStaleLevel" ],
  "firmware/test/tla/StationOta.cfg" => [ "StationOta.tla", :holds, 51 ],
  "firmware/test/tla/StationOtaAsWas.cfg" => [ "StationOta.tla", :breaks, "LocalNotStarvedWhenPaused" ],
  "firmware/test/tla/StatusPush.cfg" => [ "StatusPush.tla", :holds, 242314 ],
  "firmware/test/tla/StatusPushAsWas.cfg" => [ "StatusPush.tla", :breaks, "RevisionCurrent" ],
  "firmware/test/tla/StatusPushEfb.cfg" => [ "StatusPush.tla", :holds, 31149 ],
  "firmware/test/tla/StatusPushEfbAsWas.cfg" => [ "StatusPush.tla", :breaks, "RevisionCurrent" ],
  "firmware/test/tla/StorePool.cfg" => [ "StorePool.tla", :holds, 29452 ],
  "firmware/test/tla/StorePoolAsWasErase.cfg" => [ "StorePool.tla", :breaks, "RamMatchesFlash" ],
  "firmware/test/tla/StorePoolAsWasRoom.cfg" => [ "StorePool.tla", :breaks, "RamMatchesFlash" ],
  "firmware/test/tla/StorePoolAsWasSpare.cfg" => [ "StorePool.tla", :breaks, "NoStarvedByClosedSpare" ],
  "firmware/test/tla/TrafficEviction.cfg" => [ "TrafficEviction.tla", :holds, 700 ],
  "firmware/test/tla/TrafficEvictionAsWas.cfg" => [ "TrafficEviction.tla", :breaks, "LiveNeverEvictedByExpired" ],
  "firmware/test/tla/TrafficEvictionNoFilter.cfg" => [ "TrafficEviction.tla", :breaks, "NoExpiredAdmitted" ],
  "firmware/test/tla/TrafficEvictionNoWeight.cfg" => [ "TrafficEviction.tla", :breaks, "LiveNeverEvictedByExpired" ],
  "firmware/test/tla/TrafficLease.cfg" => [ "TrafficLease.tla", :holds, 2200 ],
  "firmware/test/tla/TrafficLeaseAsWas.cfg" => [ "TrafficLease.tla", :breaks, "NoExpiryFlare" ],
  "firmware/test/tla/TrafficLeaseFormationAsWas.cfg" => [ "TrafficLease.tla", :breaks, "FormationForgottenWithTable" ],
  "firmware/test/tla/TrafficLeaseReturningAsWas.cfg" => [ "TrafficLease.tla", :breaks, "ReturningCloserNotSilenced" ],
  "firmware/test/tla/UpdateFlow.cfg" => [ "UpdateFlow.tla", :holds, 4240 ],
  "firmware/test/tla/UpdateFlowAloft.cfg" => [ "UpdateFlow.tla", :breaks, "InstallExpected" ],
  "firmware/test/tla/UpdateFlowAsWas.cfg" => [ "UpdateFlow.tla", :breaks, "NoTimeoutOverInstall" ],
  "firmware/test/tla/UpdateFlowHeldDrop.cfg" => [ "UpdateFlow.tla", :breaks, "InstallExpected" ],
  "firmware/test/tla/UpdateFlowLastChunkDrop.cfg" => [ "UpdateFlow.tla", :holds, 22283 ],
  "firmware/test/tla/UpdateFlowStaleUpload.cfg" => [ "UpdateFlow.tla", :holds, 1474 ],
  "firmware/test/tla/UpdateFlowStaleUploadAsWas.cfg" => [ "UpdateFlow.tla", :breaks, "NoStaleUploadInterference" ],
  "firmware/test/tla/UpdateFlowStation.cfg" => [ "UpdateFlow.tla", :holds, 7887 ],
  "firmware/test/tla/UpdateFlowStationCommitAsWas.cfg" => [ "UpdateFlow.tla", :breaks, "NoUploadDuringReboot" ],
  "firmware/test/tla/UpdateFlowStationNoBusy.cfg" => [ "UpdateFlow.tla", :breaks, "SingleStagingOwner" ],
  "firmware/test/tla/UpdateFlowStationNoRelease.cfg" => [ "UpdateFlow.tla", :breaks, "StagingReleasedWhenIdle" ],
  "firmware/test/tla/UpdateFlowStationNoReserve.cfg" => [ "UpdateFlow.tla", :breaks, "PromptReservesStaging" ],
  "firmware/test/tla/UpdateFlowStationTrusted.cfg" => [ "UpdateFlow.tla", :holds, 4818 ],
  "firmware/test/tla/UpdateFlowUntrusted.cfg" => [ "UpdateFlow.tla", :holds, 8085 ],
  "firmware/test/tla/UplinkDwell.cfg" => [ "UplinkDwell.tla", :holds, 976 ],
  "firmware/test/tla/UplinkDwellJoinAsWas.cfg" => [ "UplinkDwell.tla", :breaks, "NoMidTxCutoff" ],
  "firmware/test/tla/UplinkDwellNoAbortAsWas.cfg" => [ "UplinkDwell.tla", :breaks, "NoExpiredDeferral" ],
  "firmware/test/tla/UtcAnchor.cfg" => [ "UtcAnchor.tla", :holds, 2181 ],
  "firmware/test/tla/UtcAnchorAsWas.cfg" => [ "UtcAnchor.tla", :breaks, "SettledRight" ],
  "firmware/test/tla/UtcAnchorSlowDrift.cfg" => [ "UtcAnchor.tla", :holds, 2259 ],
  "firmware/test/tla/UtcAnchorSlowDriftAsWas.cfg" => [ "UtcAnchor.tla", :breaks, "SettledRight" ],
  "server/test/tla/ActivationNotices.cfg" => [ "ActivationNotices.tla", :holds, 39 ],
  "server/test/tla/ActivationNoticesAsWas.cfg" => [ "ActivationNotices.tla", :breaks, "SaidOnPage" ],
  "server/test/tla/AircraftPage.cfg" => [ "AircraftPage.tla", :holds, 166938 ],
  "server/test/tla/AircraftPageAsWas.cfg" => [ "AircraftPage.tla", :breaks, "SetsHitWhatWasShown" ],
  "server/test/tla/AircraftPageDrop.cfg" => [ "AircraftPage.tla", :holds, 11904 ],
  "server/test/tla/AircraftPageDropAsWas.cfg" => [ "AircraftPage.tla", :breaks, "EditorMatchesList" ],
  "server/test/tla/AircraftPageNarrowAsWas.cfg" => [ "AircraftPage.tla", :breaks, "EditorMatchesList" ],
  "server/test/tla/AircraftPageNoCheck.cfg" => [ "AircraftPage.tla", :breaks, "PageShowsOneList" ],
  "server/test/tla/AircraftPageNoOpened.cfg" => [ "AircraftPage.tla", :breaks, "SetsHitWhatWasShown" ],
  "server/test/tla/AircraftPageNoPush.cfg" => [ "AircraftPage.tla", :breaks, "Converges" ],
  "server/test/tla/AircraftPageOldFirmware.cfg" => [ "AircraftPage.tla", :holds, 1170 ],
  "server/test/tla/BriefingTabs.cfg" => [ "BriefingTabs.tla", :holds, 75 ],
  "server/test/tla/BriefingTabsAsWas.cfg" => [ "BriefingTabs.tla", :breaks, "NoMisleadingPermissionError" ],
  "server/test/tla/BriefingTabsNoBusyGuard.cfg" => [ "BriefingTabs.tla", :breaks, "NoStolenWork" ],
  "server/test/tla/BriefingTabsNoCancelConnect.cfg" => [ "BriefingTabs.tla", :breaks, "SingleOwner" ],
  "server/test/tla/BriefingTabsNoHandOff.cfg" => [ "BriefingTabs.tla", :breaks, "NoFalseClaimed" ],
  "server/test/tla/BriefingTabsNoRestoreGuard.cfg" => [ "BriefingTabs.tla", :breaks, "NoFalseClaimed" ],
  "server/test/tla/BriefingTabsNoTimeoutRefuse.cfg" => [ "BriefingTabs.tla", :breaks, "SingleOwner" ],
  "server/test/tla/BriefingTabsSettles.cfg" => [ "BriefingTabs.tla", :holds, 75 ],
  "server/test/tla/FirmwareChannel.cfg" => [ "FirmwareChannel.tla", :holds, 102194 ],
  "server/test/tla/FirmwareChannelAsWas.cfg" => [ "FirmwareChannel.tla", :breaks, "ChannelIsChoice" ],
  "server/test/tla/FirmwareChannelNoAdopt.cfg" => [ "FirmwareChannel.tla", :breaks, "Settles" ],
  "server/test/tla/FirmwareChannelNoCable.cfg" => [ "FirmwareChannel.tla", :breaks, "CurrentIsTrue" ],
  "server/test/tla/FirmwareChannelNoChoice.cfg" => [ "FirmwareChannel.tla", :breaks, "ChannelIsChoice" ],
  "server/test/tla/FirmwareChannelNoHop.cfg" => [ "FirmwareChannel.tla", :breaks, "WaitIsReal" ],
  "server/test/tla/FirmwareChannelNoPending.cfg" => [ "FirmwareChannel.tla", :breaks, "ChannelIsChoice" ],
  "server/test/tla/FirmwareChannelNoRecord.cfg" => [ "FirmwareChannel.tla", :breaks, "ChannelIsChoice" ],
  "server/test/tla/FirmwareChannelNoTime.cfg" => [ "FirmwareChannel.tla", :breaks, "ChannelIsChoice" ],
  "server/test/tla/FirmwareChannelNoTrack.cfg" => [ "FirmwareChannel.tla", :breaks, "TrackIsTold" ],
  "server/test/tla/FirmwareChannelNoWait.cfg" => [ "FirmwareChannel.tla", :breaks, "CurrentIsTrue" ],
  "server/test/tla/FirmwarePage.cfg" => [ "FirmwarePage.tla", :holds, 58020 ],
  "server/test/tla/FirmwarePageAsWas.cfg" => [ "FirmwarePage.tla", :breaks, "DoneMeansInstalled" ],
  "server/test/tla/FirmwarePageNotice.cfg" => [ "FirmwarePage.tla", :holds, 349 ],
  "server/test/tla/FirmwarePageNoticeAsWas.cfg" => [ "FirmwarePage.tla", :breaks, "ChannelOfferEnabled" ],
  "server/test/tla/FirmwarePageNoticeWipeAsWas.cfg" => [ "FirmwarePage.tla", :breaks, "SectionNoticeKept" ],
  "server/test/tla/FirmwareStretch.cfg" => [ "FirmwareStretch.tla", :holds, 169396 ],
  "server/test/tla/FirmwareStretchAsWas.cfg" => [ "FirmwareStretch.tla", :breaks, "BootloaderIsRead" ],
  "server/test/tla/FirmwareStretchNoGuard.cfg" => [ "FirmwareStretch.tla", :breaks, "StretchesInOrder" ],
  "server/test/tla/FirmwareStretchNoKeep.cfg" => [ "FirmwareStretch.tla", :breaks, "BootloaderIsRead" ],
  "server/test/tla/FirmwareStretchNoNewest.cfg" => [ "FirmwareStretch.tla", :breaks, "BootloaderIsRead" ],
  "server/test/tla/FirmwareStretchNoOrder.cfg" => [ "FirmwareStretch.tla", :breaks, "BootloaderIsRead" ],
  "server/test/tla/LinkChoice.cfg" => [ "LinkChoice.tla", :holds, 35158 ],
  "server/test/tla/LinkChoiceAsWas.cfg" => [ "LinkChoice.tla", :breaks, "NoBrokenAction" ],
  "server/test/tla/LinkChoiceNoActivator.cfg" => [ "LinkChoice.tla", :breaks, "NoLostWork" ],
  "server/test/tla/LinkChoiceNoBleFirst.cfg" => [ "LinkChoice.tla", :breaks, "BluetoothFirst" ],
  "server/test/tla/LinkChoiceNoCandidate.cfg" => [ "LinkChoice.tla", :breaks, "NoWrongUnit" ],
  "server/test/tla/LinkChoiceNoChecklist.cfg" => [ "LinkChoice.tla", :breaks, "NoNeedlessReinstall" ],
  "server/test/tla/LinkChoiceNoClosed.cfg" => [ "LinkChoice.tla", :breaks, "NoSilentFailure" ],
  "server/test/tla/LinkChoiceNoFallback.cfg" => [ "LinkChoice.tla", :breaks, "KeepsTheLink" ],
  "server/test/tla/LinkChoiceNoKnown.cfg" => [ "LinkChoice.tla", :breaks, "NoBrokenAction" ],
  "server/test/tla/LinkChoiceNoOther.cfg" => [ "LinkChoice.tla", :breaks, "NoSilentFailure" ],
  "server/test/tla/LinkChoiceNoPartner.cfg" => [ "LinkChoice.tla", :breaks, "NoSilentFailure" ],
  "server/test/tla/LinkChoiceNoProduct.cfg" => [ "LinkChoice.tla", :breaks, "NoWrongUnit" ],
  "server/test/tla/LinkChoiceNoWays.cfg" => [ "LinkChoice.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/LinkChoiceNoWords.cfg" => [ "LinkChoice.tla", :breaks, "AccurateNotice" ],
  "server/test/tla/LinkChoiceReaches.cfg" => [ "LinkChoice.tla", :holds, 35158 ],
  "server/test/tla/LinkChoiceReachesAsWas.cfg" => [ "LinkChoice.tla", :breaks, "Reaches" ],
  "server/test/tla/ScreenTest.cfg" => [ "ScreenTest.tla", :holds, 26037 ],
  "server/test/tla/ScreenTestAsWas.cfg" => [ "ScreenTest.tla", :breaks, "StopOnlyWhileArmed" ],
  "server/test/tla/ScreenTestFirmwareOnly.cfg" => [ "ScreenTest.tla", :holds, 63967 ],
  "server/test/tla/ScreenTestNoCount.cfg" => [ "ScreenTest.tla", :breaks, "PressIsSaid" ],
  "server/test/tla/ScreenTestNoEnded.cfg" => [ "ScreenTest.tla", :breaks, "OneAction" ],
  "server/test/tla/ScreenTestNoGranted.cfg" => [ "ScreenTest.tla", :breaks, "StartOnlyWhenIdle" ],
  "server/test/tla/ScreenTestNoPress.cfg" => [ "ScreenTest.tla", :breaks, "PressIsSaid" ],
  "server/test/tla/ScreenTestNoSettle.cfg" => [ "ScreenTest.tla", :breaks, "RefusalShowsStop" ],
  "server/test/tla/ScreenTestNoShown.cfg" => [ "ScreenTest.tla", :breaks, "AskOnlyShown" ],
  "server/test/tla/ScreenTestOldFirmware.cfg" => [ "ScreenTest.tla", :holds, 44855 ],
  "server/test/tla/ScreenTestOldFirmwareDrop.cfg" => [ "ScreenTest.tla", :holds, 310133 ],
  "server/test/tla/ScreenTestStaleStep.cfg" => [ "ScreenTest.tla", :breaks, "PageFollowsGlass" ],
  "server/test/tla/ScreenTestLookBack.cfg" => [ "ScreenTestLookBack.tla", :holds, 21367 ],
  "server/test/tla/ScreenTestLookBackDropAsWas.cfg" => [ "ScreenTestLookBack.tla", :breaks, "DropNeverStrands" ],
  "server/test/tla/ScreenTestLookBackRaceAsWas.cfg" => [ "ScreenTestLookBack.tla", :breaks, "ServerHasFullAnswers" ],
  "server/test/tla/ScreenTestLookBackStaleAsWas.cfg" => [ "ScreenTestLookBack.tla", :breaks, "SentMatchesFlash" ],
  "server/test/tla/SetupDrive.cfg" => [ "SetupDrive.tla", :holds, 450 ],
  "server/test/tla/SetupDriveAsWas.cfg" => [ "SetupDrive.tla", :breaks, "AccurateDriveText" ],
  "server/test/tla/SetupDriveNoBusyByHand.cfg" => [ "SetupDrive.tla", :breaks, "PortTroubleOffersByHand" ],
  "server/test/tla/SetupDriveNoDriveReason.cfg" => [ "SetupDrive.tla", :breaks, "AccurateDriveText" ],
  "server/test/tla/SetupDriveNoProbeShared.cfg" => [ "SetupDrive.tla", :breaks, "FactoryAutoRestarts" ],
  "server/test/tla/SetupDriveNoSharedProduct.cfg" => [ "SetupDrive.tla", :breaks, "GestureMatchesHardware" ],
  "server/test/tla/SetupDriveNoSoftdeviceMatch.cfg" => [ "SetupDrive.tla", :breaks, "AccurateBootloaderNotice" ],
  "server/test/tla/SetupLink.cfg" => [ "SetupLink.tla", :holds, 22630 ],
  "server/test/tla/SetupLinkAsWas.cfg" => [ "SetupLink.tla", :breaks, "NoBrokenAction" ],
  "server/test/tla/SetupLinkFinishes.cfg" => [ "SetupLink.tla", :holds, 22630 ],
  "server/test/tla/SetupLinkFinishesAsWas.cfg" => [ "SetupLink.tla", :breaks, "Finishes" ],
  "server/test/tla/SetupLinkNoAsks.cfg" => [ "SetupLink.tla", :breaks, "NothingOpensUnasked" ],
  "server/test/tla/SetupLinkNoBleFirst.cfg" => [ "SetupLink.tla", :breaks, "BluetoothFirst" ],
  "server/test/tla/SetupLinkNoCable.cfg" => [ "SetupLink.tla", :breaks, "CableBeforePhone" ],
  "server/test/tla/SetupLinkNoChoice.cfg" => [ "SetupLink.tla", :breaks, "BothOffered" ],
  "server/test/tla/SetupLinkNoImage.cfg" => [ "SetupLink.tla", :breaks, "NoBrokenAction" ],
  "server/test/tla/SetupLinkNoReenter.cfg" => [ "SetupLink.tla", :breaks, "UsbSwitchActivates" ],
  "server/test/tla/SetupLinkNoRelease.cfg" => [ "SetupLink.tla", :breaks, "PhoneGetsTheClaim" ],
  "server/test/tla/SetupLinkNoWays.cfg" => [ "SetupLink.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/SetupLinkNoWords.cfg" => [ "SetupLink.tla", :breaks, "AccurateNotice" ],
  "server/test/tla/SetupNotices.cfg" => [ "SetupNotices.tla", :holds, 332 ],
  "server/test/tla/SetupNoticesAsWas.cfg" => [ "SetupNotices.tla", :breaks, "SaidOnPanel" ],
  "server/test/tla/SetupNoticesNoConnect.cfg" => [ "SetupNotices.tla", :breaks, "SaidOnPanel" ],
  "server/test/tla/SetupNoticesNoDrop.cfg" => [ "SetupNotices.tla", :breaks, "SaidOnPanel" ],
  "server/test/tla/SetupNoticesNoPhone.cfg" => [ "SetupNotices.tla", :breaks, "SaidOnPanel" ],
  "server/test/tla/SetupNoticesNoTango.cfg" => [ "SetupNotices.tla", :breaks, "SaidOnPanel" ],
  "server/test/tla/TangoPairing.cfg" => [ "TangoPairing.tla", :holds, 18 ],
  "server/test/tla/TangoPairingAsWas.cfg" => [ "TangoPairing.tla", :breaks, "ShownWhenDone" ],
  "server/test/tla/TangoPairingNoOld.cfg" => [ "TangoPairing.tla", :breaks, "ShownWhenDone" ],
  "server/test/tla/TangoPairingNoReread.cfg" => [ "TangoPairing.tla", :breaks, "ShownWhenDone" ],
  "server/test/tla/UnitNotices.cfg" => [ "UnitNotices.tla", :holds, 12992 ],
  "server/test/tla/UnitNoticesAsWas.cfg" => [ "UnitNotices.tla", :breaks, "SaidWhereAsked" ],
  "server/test/tla/UnitNoticesNoBattery.cfg" => [ "UnitNotices.tla", :breaks, "SaidOnce" ],
  "server/test/tla/UnitNoticesNoClaims.cfg" => [ "UnitNotices.tla", :breaks, "SaidWhereAsked" ],
  "server/test/tla/UnitNoticesNoEverywhere.cfg" => [ "UnitNotices.tla", :breaks, "SaidWhereAsked" ],
  "server/test/tla/UnitNoticesNoFetch.cfg" => [ "UnitNotices.tla", :breaks, "SaidWhereAsked" ],
  "server/test/tla/UnitNoticesNoLanding.cfg" => [ "UnitNotices.tla", :breaks, "SaidOnce" ],
  "server/test/tla/UnitNoticesNoTango.cfg" => [ "UnitNotices.tla", :breaks, "SaidOnce" ],
  "server/test/tla/UnitReportingBravo.cfg" => [ "UnitReporting.tla", :holds, 118469 ],
  "server/test/tla/UnitReportingBravoChannelAsWas.cfg" => [ "UnitReporting.tla", :breaks, "ChannelNewest" ],
  "server/test/tla/UnitReportingBravoFixed.cfg" => [ "UnitReporting.tla", :holds, 615427 ],
  "server/test/tla/UnitReportingBravoLastSeenAsWas.cfg" => [ "UnitReporting.tla", :breaks, "LastSeenNewest" ],
  "server/test/tla/UnitReportingGoChannel.cfg" => [ "UnitReporting.tla", :holds, 1481336 ],
  "server/test/tla/UnitReportingGoChannelAsWas.cfg" => [ "UnitReporting.tla", :breaks, "ChannelNewest" ],
  "server/test/tla/unified/UnifiedBriefingJourney.cfg" => [ "../UnifiedBriefingJourney.tla", :holds, 6950 ],
  "server/test/tla/unified/UnifiedBriefingJourneyLive.cfg" => [ "../UnifiedBriefingJourney.tla", :holds, 6950 ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoAttempt.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "NoSilentAbandonment" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoCatalog.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "MatchingArtifact" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoChannelGate.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "StationTrackIsFixed" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoContinue.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "CanContinueHere" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoDevConsent.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "DevNeedsConsent" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoHandoff.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoNotice.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "NoSilentAbandonment" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoProof.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "DoneMeansVerified" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoResume.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "JourneySettles" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoShell.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "OneBriefing" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoTicket.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "SameDevice" ],
  "server/test/tla/unified/UnifiedBriefingJourneyNoVerdict.cfg" => [ "../UnifiedBriefingJourney.tla", :breaks, "OutcomeIsHonest" ],
  "server/test/tla/unified/UnifiedFleetRouting.cfg" => [ "../UnifiedFleetRouting.tla", :holds, 2375 ],
  "server/test/tla/unified/UnifiedFleetRoutingLive.cfg" => [ "../UnifiedFleetRouting.tla", :holds, 2375 ],
  "server/test/tla/unified/UnifiedFleetRoutingNoAddress.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "WriteRequiresTarget" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoBackpressure.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "ReplySlotIsSafe" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoBarrier.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "SoleLiveOnly" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoConnect.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "OpenAtRightStep" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoEpoch.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "OldEpochIsInert" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoForget.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "ForgetHolds" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoNamespace.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "NoCrossProductMerge" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoPreview.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "PreviewIsInert" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoQueue.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "EveryArrivalIsShown" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoService.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "EveryArrivalSettles" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoSettle.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "DiscoverySettles" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoStation.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "EveryArrivalIsShown" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoTimeout.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "OldFirmwareNeverHangs" ],
  "server/test/tla/unified/UnifiedFleetRoutingNoWords.cfg" => [ "../UnifiedFleetRouting.tla", :breaks, "LiveWordsNeedALiveLink" ],
  "server/test/tla/unified/UnifiedSetupFlash.cfg" => [ "../UnifiedSetupFlash.tla", :holds, 1923 ],
  "server/test/tla/unified/UnifiedSetupFlashLive.cfg" => [ "../UnifiedSetupFlash.tla", :holds, 1923 ],
  "server/test/tla/unified/UnifiedSetupFlashNoAccurateClaim.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "PhysicalMatch" ],
  "server/test/tla/unified/UnifiedSetupFlashNoAdopt.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "AdoptBeforeInstall" ],
  "server/test/tla/unified/UnifiedSetupFlashNoClaim.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "SilentBoardNeedsClaim" ],
  "server/test/tla/unified/UnifiedSetupFlashNoClass.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoCrossFlash" ],
  "server/test/tla/unified/UnifiedSetupFlashNoDigest.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "FactoryIntact" ],
  "server/test/tla/unified/UnifiedSetupFlashNoDriveMatch.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoWriteContradictsEvidence" ],
  "server/test/tla/unified/UnifiedSetupFlashNoEmptyPage.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "TrustSeeded" ],
  "server/test/tla/unified/UnifiedSetupFlashNoFallback.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedSetupFlashNoGesture.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedSetupFlashNoIntent.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "BoardDoesNotChooseProduct" ],
  "server/test/tla/unified/UnifiedSetupFlashNoLength.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "FactoryIntact" ],
  "server/test/tla/unified/UnifiedSetupFlashNoOffset.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "TrailerSurvives" ],
  "server/test/tla/unified/UnifiedSetupFlashNoReadback.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "WrittenIsNotVerified" ],
  "server/test/tla/unified/UnifiedSetupFlashNoReconnect.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "Finishes" ],
  "server/test/tla/unified/UnifiedSetupFlashNoRecovery.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedSetupFlashNoReturnVeto.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoSelfInterrupt" ],
  "server/test/tla/unified/UnifiedSetupFlashNoSerialOnly.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "SerialCanFlashEsp" ],
  "server/test/tla/unified/UnifiedSetupFlashNoSilicon.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoWriteContradictsEvidence" ],
  "server/test/tla/unified/UnifiedSetupFlashNoSoftDevice.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoWriteContradictsEvidence" ],
  "server/test/tla/unified/UnifiedSetupFlashNoTrailer.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "FactoryIntact" ],
  "server/test/tla/unified/UnifiedSetupFlashNoTrust.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "TrustSeeded" ],
  "server/test/tla/unified/UnifiedSetupFlashNoVeto.cfg" => [ "../UnifiedSetupFlash.tla", :breaks, "NoSelfInterrupt" ],
  "server/test/tla/unified/UnifiedSetupOnboarding.cfg" => [ "../UnifiedSetupOnboarding.tla", :holds, 10704 ],
  "server/test/tla/unified/UnifiedSetupOnboardingLive.cfg" => [ "../UnifiedSetupOnboarding.tla", :holds, 10704 ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoBravo.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "BravoNeverActivates" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoCable.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "CableBeforePhone" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoContinue.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "CanContinueHere" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoContinueProbe.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "ResumeRequiresProbe" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoFields.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "SkypostNeverAsksAircraft" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoForward.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoHandoffProgress.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "HandoffCompletes" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoHealth.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "DoneSaysOnlyWhatIsKnown" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoJoinError.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "FailedJoinIsSaid" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoMutual.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "DoneMeansVerified" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoNewBoard.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "ClosedChooserHasExit" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoPrivacy.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "NoSecretExposure" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoReadback.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "ActivatedOnlyAfterReadback" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoReadbackProgress.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "OnboardingCompletes" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoReconcile.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "NoRepeatUnlock" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoRelease.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "ReleaseBeforeHandoff" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoReprobe.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "ResumeRequiresProbe" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoStaleGuard.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "StaleInstallCannotBind" ],
  "server/test/tla/unified/UnifiedSetupOnboardingNoWays.cfg" => [ "../UnifiedSetupOnboarding.tla", :breaks, "NoDeadEnd" ],
  "server/test/tla/unified/UnifiedStationUpdate.cfg" => [ "../UnifiedStationUpdate.tla", :holds, 1467 ],
  "server/test/tla/unified/UnifiedStationUpdateLive.cfg" => [ "../UnifiedStationUpdate.tla", :holds, 1467 ],
  "server/test/tla/unified/UnifiedStationUpdateNoCancel.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "CancelClosesWindow" ],
  "server/test/tla/unified/UnifiedStationUpdateNoDeadline.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "UpdateResolves" ],
  "server/test/tla/unified/UnifiedStationUpdateNoExpiry.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "PromptShownMeansDeviceAsks" ],
  "server/test/tla/unified/UnifiedStationUpdateNoImage.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "NoUnsafeSwap" ],
  "server/test/tla/unified/UnifiedStationUpdateNoLockout.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "RefusalLocksPeer" ],
  "server/test/tla/unified/UnifiedStationUpdateNoPower.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "NoUnsafeSwap" ],
  "server/test/tla/unified/UnifiedStationUpdateNoProductionKey.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "ProdNeverDowngrades" ],
  "server/test/tla/unified/UnifiedStationUpdateNoQuiesce.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "OneStagingOwner" ],
  "server/test/tla/unified/UnifiedStationUpdateNoReleaseStaging.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "PromptReleasesStaging" ],
  "server/test/tla/unified/UnifiedStationUpdateNoReservation.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "OneStagingOwner" ],
  "server/test/tla/unified/UnifiedStationUpdateNoTarget.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "AttemptBoundToTarget" ],
  "server/test/tla/unified/UnifiedStationUpdateNoTrialTimer.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "StationTrialResolves" ],
  "server/test/tla/unified/UnifiedStationUpdateNoVerdict.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "SuccessRequiresConfirmation" ],
  "server/test/tla/unified/UnifiedStationUpdateNoWarning.cfg" => [ "../UnifiedStationUpdate.tla", :breaks, "TrialNeedsAreSaid" ],
  "server/test/tla/unified/UnifiedTabOwnership.cfg" => [ "../UnifiedTabOwnership.tla", :holds, 807 ],
  "server/test/tla/unified/UnifiedTabOwnershipLive.cfg" => [ "../UnifiedTabOwnership.tla", :holds, 807 ],
  "server/test/tla/unified/UnifiedTabOwnershipNoAbortRelease.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "AbortReleases" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoAtomic.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "SingleOwner" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoBusy.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "NoStolenWork" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoCancel.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "CancelledStaysClosed" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoLease.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "SingleOwner" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoPortProbe.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "RightPort" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoRetry.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "TabSettles" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoTimeout.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "NoMisleadingError" ],
  "server/test/tla/unified/UnifiedTabOwnershipNoWatcherGuard.cfg" => [ "../UnifiedTabOwnership.tla", :breaks, "NoMidFlashHijack" ]
}

def tlc_outcome(jar, spec_dir, spec_name, config_arg, workers:, fast_startup: false)
  Dir.mktmpdir do |scratch|
    meta = File.join(scratch, "meta")
    tmp = File.join(scratch, "tmp")
    Dir.mkdir(meta)
    Dir.mkdir(tmp)
    jvm = [
      "java", "-Djava.io.tmpdir=#{tmp}", "-DTLA-Library=#{spec_dir}",
      "-XX:+UseParallelGC", "-XX:ParallelGCThreads=#{workers}"
    ]
    jvm << "-XX:TieredStopAtLevel=1" if fast_startup
    output, status = Open3.capture2e(*jvm, "-cp", jar, "tlc2.TLC", "-workers", workers.to_s, "-cleanup",
                                     "-metadir", meta, "-config", config_arg, spec_name, chdir: spec_dir)
    return classify(output, status.exitstatus, tlc: true)
  end
end

def native_outcome(checker, spec_dir, spec_name, config_arg, workers:)
  Dir.mktmpdir do |scratch|
    output, status = Open3.capture2e(
      checker, "-DTLA-Library=#{spec_dir}", "-workers", workers.to_s,
      "-config", File.expand_path(config_arg, spec_dir), File.join(spec_dir, spec_name),
      chdir: scratch
    )
    return classify(output, status.exitstatus, tlc: false)
  end
end

def classify(output, exit_status, tlc:)
  if exit_status == 0 && output.include?("Model checking completed. No error has been found.")
    distinct = output.scan(/(\d+)\s+distinct states found/).last&.first&.to_i
    return [ :holds, distinct ] if distinct
  end
  if [ 11, 12, 13, 14 ].include?(exit_status)
    if (match = output.match(/Invariant\s+([A-Za-z0-9_]+)\s+is violated/))
      return [ :breaks, match[1] ]
    elsif (match = output.match(/Action property\s+([A-Za-z0-9_]+)\s+is violated/))
      return [ :breaks, match[1] ]
    elsif (match = output.match(/Temporal property\s+([A-Za-z0-9_]+)\s+was violated/))
      return [ :breaks, match[1] ]
    elsif (match = output.match(/Property\s+([A-Za-z0-9_]+)\s+was violated/))
      return [ :breaks, match[1] ]
    elsif output.include?("Temporal properties were violated")
      return [ :breaks, tlc ? :temporal_any : "Temporal" ]
    elsif output.include?("Deadlock reached")
      return [ :breaks, "Deadlock" ]
    end
  end
  [ :error, "exit=#{exit_status}\n#{output}" ]
end

def config_properties(config)
  properties = []
  in_properties = false
  File.read(File.join(ROOT, config)).each_line do |line|
    cleaned = line.sub(/\\\*.*/, "").strip
    next if cleaned.empty?
    if (match = cleaned.match(/\APROPERT(?:Y|IES)\b(.*)/))
      in_properties = true
      properties.concat(match[1].scan(/[A-Za-z0-9_]+/))
    elsif cleaned.match?(/\A[A-Z][A-Z0-9_]*\b/)
      in_properties = false
    elsif in_properties
      properties.concat(cleaned.scan(/[A-Za-z0-9_]+/))
    end
  end
  properties
end

def matches_expected?(found, expected_kind, expected_detail, config)
  kind, detail = found
  return false unless kind == expected_kind
  if expected_kind == :breaks && detail == :temporal_any
    return config_properties(config).include?(expected_detail)
  end
  detail == expected_detail
end

def outcome(checker, spec_dir, spec_name, config_arg, workers:, fast_startup: false)
  if checker.end_with?(".jar")
    tlc_outcome(checker, spec_dir, spec_name, config_arg, workers:, fast_startup:)
  else
    native_outcome(checker, spec_dir, spec_name, config_arg, workers:)
  end
end

CACHE_VERSION = "v2"

def has_temporal?(config)
  File.read(File.join(ROOT, config)).match?(/^\s*PROPERT(?:Y|IES)\b/)
end

def heavy_config?(config, expected)
  expected == :holds || has_temporal?(config)
end

def config_weight(config, expected_kind, expected_detail)
  temporal = has_temporal?(config)
  if expected_kind == :holds
    temporal ? expected_detail.to_i * 10 : expected_detail.to_i
  else
    temporal ? 1_000_000 : 1
  end
end

def transitive_tla_files(folder, spec, seen = {})
  path = File.join(folder, spec)
  return seen if seen.key?(path) || !File.exist?(path)
  content = File.read(path)
  seen[path] = content
  content.scan(/\b(?:EXTENDS|INSTANCE)\s+([A-Za-z0-9_,\s]+)/).flatten.each do |names|
    names.split(/[,\s]+/).each do |name|
      next if name.empty?
      candidate = "#{name}.tla"
      transitive_tla_files(folder, candidate, seen) if File.exist?(File.join(folder, candidate))
    end
  end
  seen
end

def spec_digest_for(folder, spec, cache)
  key = [ folder, spec ]
  cache[key] ||= begin
    digest = Digest::SHA256.new
    transitive_tla_files(folder, spec).sort.each do |path, content|
      digest.update(File.basename(path))
      digest.update(content)
    end
    digest.hexdigest
  end
end

def config_digest(script_digest, checker_digest, spec_digest, config, expected_kind, expected_detail)
  digest = Digest::SHA256.new
  digest.update(CACHE_VERSION)
  digest.update(script_digest)
  digest.update(checker_digest)
  digest.update(spec_digest)
  digest.update(config)
  digest.update(File.read(File.join(ROOT, config)))
  digest.update("#{expected_kind}:#{expected_detail}")
  digest.hexdigest
end

cache_dir = nil
args = ARGV.dup
if args[0] == "--cache-dir"
  args.shift
  cache_dir = File.expand_path(args.shift || abort(USAGE))
  FileUtils.mkdir_p(cache_dir)
end

checker = File.expand_path(args.fetch(0) { abort USAGE })
folders = args.drop(1).map { |folder| File.expand_path(folder) }
abort USAGE if folders.empty?

configs = folders.flat_map do |folder|
  Dir.glob("**/*.cfg", base: folder)
     .reject { |relative| (relative.split("/")[0...-1] & EXCLUDED_SUBDIRS).any? }
     .sort
     .map { |config| File.join(folder, config).delete_prefix("#{ROOT}/") }
end.uniq
folder_prefixes = folders.map { |folder| "#{folder.delete_prefix("#{ROOT}/")}/" }
scoped_expected = EXPECTED.keys.select { |key| folder_prefixes.any? { |prefix| key.start_with?(prefix) } }

unchecked = configs - scoped_expected
abort "FAIL: no expected outcome for #{unchecked.join(', ')}" if unchecked.any?
missing = scoped_expected - configs
abort "FAIL: expected config missing on disk: #{missing.join(', ')}" if missing.any?

script_digest = cache_dir ? Digest::SHA256.file(__FILE__).hexdigest : ""
checker_digest = cache_dir ? Digest::SHA256.file(checker).hexdigest : ""
spec_digests = {}
tlc_mode = checker.end_with?(".jar")

cpus = Etc.nprocessors
heavy_workers = [ cpus / 2, 1 ].max
results = Array.new(configs.size)
pending = []

configs.each_with_index do |config, index|
  spec, expected_kind, expected_detail = EXPECTED.fetch(config)
  config_path = File.join(ROOT, config)
  spec_path = File.expand_path(spec, File.dirname(config_path))
  spec_dir = File.dirname(spec_path)
  spec_name = File.basename(spec_path)
  config_arg = config_path.start_with?("#{spec_dir}/") ? config_path.delete_prefix("#{spec_dir}/") : config_path
  cache_file = cache_dir && File.join(
    cache_dir,
    "#{config_digest(script_digest, checker_digest, spec_digest_for(spec_dir, spec_name, spec_digests), config, expected_kind, expected_detail)}.ok"
  )
  if cache_file && File.exist?(cache_file)
    results[index] = [ expected_kind, expected_detail, :cached ]
  else
    weight = config_weight(config, expected_kind, expected_detail)
    pending << [ config, index, spec_dir, spec_name, config_arg, expected_kind, expected_detail, cache_file, weight, heavy_config?(config, expected_kind) ]
  end
end

pending.sort_by! { |item| [ -item[8], item[1] ] }
total_weight = pending.sum { |item| item[8] }

mutex = Thread::Mutex.new
available = Thread::ConditionVariable.new
free_cores = cpus

threads = pending.map do |config, index, spec_dir, spec_name, config_arg, expected_kind, expected_detail, cache_file, weight, is_heavy|
  workers = if pending.size == 1
    cpus
  elsif tlc_mode
    is_heavy ? heavy_workers : 1
  elsif weight * cpus >= total_weight * 2 && weight >= 1_000_000
    cpus
  elsif weight >= 1_000_000
    heavy_workers
  else
    1
  end
  mutex.synchronize do
    available.wait(mutex) while free_cores < workers
    free_cores -= workers
  end
  Thread.new do
    found = outcome(checker, spec_dir, spec_name, config_arg, workers:, fast_startup: !is_heavy)
    File.write(cache_file, "ok\n") if cache_file && matches_expected?(found, expected_kind, expected_detail, config)
    results[index] = found
  ensure
    mutex.synchronize do
      free_cores += workers
      available.broadcast
    end
  end
end
threads.each(&:join)

failed = configs.each_with_index.filter_map do |config, index|
  _, expected_kind, expected_detail = EXPECTED.fetch(config)
  found = results[index]
  if found[2] == :cached
    warn "#{config}: #{expected_kind} (#{expected_detail}, cached)"
    next nil
  end
  ok = matches_expected?(found, expected_kind, expected_detail, config)
  if found[0] == :error
    warn "#{config}: checker did not finish\n#{found[1]}"
  else
    warn "#{config}: #{found[0]} (#{found[1]})"
  end
  config unless ok
end
abort "FAIL: #{failed.join(', ')} did not end as expected" if failed.any?
warn "OK: every model holds with its expected state count, and every broken configuration violates its expected property."

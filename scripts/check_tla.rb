#!/usr/bin/env ruby
require "etc"
require "open3"
require "tmpdir"

USAGE = "usage: scripts/check_tla.rb CHECKER FOLDER..."
ROOT = File.expand_path("..", __dir__)
EXPECTED = {
  "firmware/test/tla/Aboard.cfg" => [ "Aboard.tla", :holds ],
  "firmware/test/tla/AboardGlass.cfg" => [ "AboardGlass.tla", :holds ],
  "firmware/test/tla/AboardGlassAsWas.cfg" => [ "AboardGlass.tla", :breaks ],
  "firmware/test/tla/AboardHold.cfg" => [ "AboardHold.tla", :holds ],
  "firmware/test/tla/AdsbTrack.cfg" => [ "AdsbTrack.tla", :holds ],
  "firmware/test/tla/AdsbTrackAsWas.cfg" => [ "AdsbTrack.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccess.cfg" => [ "AdslMediaAccess.tla", :holds ],
  "firmware/test/tla/AdslMediaAccessAirborne.cfg" => [ "AdslMediaAccess.tla", :holds ],
  "firmware/test/tla/AdslMediaAccessNoCut.cfg" => [ "AdslMediaAccess.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccessNoSilent.cfg" => [ "AdslMediaAccess.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccessNoTurn.cfg" => [ "AdslMediaAccess.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccessNoWithdraw.cfg" => [ "AdslMediaAccess.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccessSbQ4.cfg" => [ "AdslMediaAccess.tla", :breaks ],
  "firmware/test/tla/AdslMediaAccessWindowB.cfg" => [ "AdslMediaAccess.tla", :holds ],
  "firmware/test/tla/AdslSchedule.cfg" => [ "AdslSchedule.tla", :holds ],
  "firmware/test/tla/AdslScheduleNoEarlier.cfg" => [ "AdslSchedule.tla", :breaks ],
  "firmware/test/tla/AdslScheduleNoScheduled.cfg" => [ "AdslSchedule.tla", :breaks ],
  "firmware/test/tla/AdslScheduleOddRetry.cfg" => [ "AdslSchedule.tla", :breaks ],
  "firmware/test/tla/AdslScheduleSbQ5.cfg" => [ "AdslSchedule.tla", :breaks ],
  "firmware/test/tla/AdslScheduleTenSeconds.cfg" => [ "AdslSchedule.tla", :breaks ],
  "firmware/test/tla/AdslScheduleUnnamed.cfg" => [ "AdslSchedule.tla", :holds ],
  "firmware/test/tla/AdslSoftVersioning.cfg" => [ "AdslSoftVersioning.tla", :holds ],
  "firmware/test/tla/AdslSoftVersioningNoHold.cfg" => [ "AdslSoftVersioning.tla", :breaks ],
  "firmware/test/tla/AdslSoftVersioningNoReread.cfg" => [ "AdslSoftVersioning.tla", :breaks ],
  "firmware/test/tla/AdslSoftVersioningStatusForgottenFirst.cfg" => [ "AdslSoftVersioning.tla", :holds ],
  "firmware/test/tla/AircraftMenu.cfg" => [ "AircraftMenu.tla", :holds ],
  "firmware/test/tla/AircraftMenuNoPinned.cfg" => [ "AircraftMenu.tla", :breaks ],
  "firmware/test/tla/AircraftNotices.cfg" => [ "AircraftNotices.tla", :holds ],
  "firmware/test/tla/AircraftNoticesAsWas.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftNoticesFlarm.cfg" => [ "AircraftNotices.tla", :holds ],
  "firmware/test/tla/AircraftNoticesNoCallsign.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftNoticesNoOldest.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftNoticesNoOnGlass.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftNoticesNoReplace.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftNoticesNoTransponder.cfg" => [ "AircraftNotices.tla", :breaks ],
  "firmware/test/tla/AircraftSets.cfg" => [ "AircraftSets.tla", :holds ],
  "firmware/test/tla/AircraftSetsAsWas.cfg" => [ "AircraftSets.tla", :breaks ],
  "firmware/test/tla/AircraftSetsNoNameUse.cfg" => [ "AircraftSets.tla", :breaks ],
  "firmware/test/tla/AircraftSetsNoRevision.cfg" => [ "AircraftSets.tla", :breaks ],
  "firmware/test/tla/AircraftSetsNoShift.cfg" => [ "AircraftSets.tla", :breaks ],
  "firmware/test/tla/AircraftSetsNoTaken.cfg" => [ "AircraftSets.tla", :breaks ],
  "firmware/test/tla/AircraftSetsThree.cfg" => [ "AircraftSets.tla", :holds ],
  "firmware/test/tla/AlptasVerdict.cfg" => [ "AlptasVerdict.tla", :holds ],
  "firmware/test/tla/AlptasVerdictAsWas.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoKeySearch.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoRangeGate.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoRetry.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoSubtype.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoUnratedWindow.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictNoVersion.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictRatedSearch.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictSubtypeAfterKey.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictVersionAfterKey.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/AlptasVerdictWholeByte.cfg" => [ "AlptasVerdict.tla", :breaks ],
  "firmware/test/tla/Bearingless.cfg" => [ "Bearingless.tla", :holds ],
  "firmware/test/tla/BearinglessAsWas.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessNoGoDedup.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessNoOwnFilter.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessNoRefresh.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessNoSettle.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessRefreshBySend.cfg" => [ "Bearingless.tla", :breaks ],
  "firmware/test/tla/BearinglessSync.cfg" => [ "BearinglessSync.tla", :holds ],
  "firmware/test/tla/BearinglessSyncAsWas.cfg" => [ "BearinglessSync.tla", :breaks ],
  "firmware/test/tla/BearinglessSyncDrops.cfg" => [ "BearinglessSync.tla", :breaks ],
  "firmware/test/tla/BravoAddress.cfg" => [ "BravoAddress.tla", :holds ],
  "firmware/test/tla/BravoAddressNoClear.cfg" => [ "BravoAddress.tla", :breaks ],
  "firmware/test/tla/BravoAddressNoDown.cfg" => [ "BravoAddress.tla", :breaks ],
  "firmware/test/tla/BravoButtonAlarm.cfg" => [ "BravoButton.tla", :holds ],
  "firmware/test/tla/BravoButtonAlarmAsWas.cfg" => [ "BravoButton.tla", :breaks ],
  "firmware/test/tla/BravoButtonPairing.cfg" => [ "BravoButton.tla", :holds ],
  "firmware/test/tla/BravoButtonPairingAsWas.cfg" => [ "BravoButton.tla", :breaks ],
  "firmware/test/tla/BravoButtonPrompt.cfg" => [ "BravoButton.tla", :holds ],
  "firmware/test/tla/BravoButtonPromptAsWas.cfg" => [ "BravoButton.tla", :breaks ],
  "firmware/test/tla/BravoGlass.cfg" => [ "BravoGlass.tla", :holds ],
  "firmware/test/tla/BravoGlassAsWas.cfg" => [ "BravoGlass.tla", :breaks ],
  "firmware/test/tla/BravoGlassNoFrame.cfg" => [ "BravoGlass.tla", :breaks ],
  "firmware/test/tla/BravoGlassNoHeard.cfg" => [ "BravoGlass.tla", :breaks ],
  "firmware/test/tla/BravoGlassNoOneLine.cfg" => [ "BravoGlass.tla", :breaks ],
  "firmware/test/tla/BravoGlassNoRefusal.cfg" => [ "BravoGlass.tla", :breaks ],
  "firmware/test/tla/CaptureRotation.cfg" => [ "CaptureRotation.tla", :holds ],
  "firmware/test/tla/CaptureRotationAsWas.cfg" => [ "CaptureRotation.tla", :breaks ],
  "firmware/test/tla/ChargeLamp.cfg" => [ "ChargeLamp.tla", :holds ],
  "firmware/test/tla/ChargeLampCableMode.cfg" => [ "ChargeLamp.tla", :holds ],
  "firmware/test/tla/ChargeLampGo.cfg" => [ "ChargeLamp.tla", :holds ],
  "firmware/test/tla/ChargeLampGoAsWas.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampGoCableMode.cfg" => [ "ChargeLamp.tla", :holds ],
  "firmware/test/tla/ChargeLampNoAloft.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoArm.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoLamp.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoRecheck.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoResettle.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoSettle.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ChargeLampNoUnderway.cfg" => [ "ChargeLamp.tla", :breaks ],
  "firmware/test/tla/ConfigSessionImage.cfg" => [ "ConfigSession.tla", :holds ],
  "firmware/test/tla/ConfigSessionImageAsWas.cfg" => [ "ConfigSession.tla", :breaks ],
  "firmware/test/tla/ConfigSessionTrust.cfg" => [ "ConfigSession.tla", :holds ],
  "firmware/test/tla/ConfigSessionTrustAsWas.cfg" => [ "ConfigSession.tla", :breaks ],
  "firmware/test/tla/FlightLogSession.cfg" => [ "FlightLogSession.tla", :holds ],
  "firmware/test/tla/FlightLogSessionAsWas.cfg" => [ "FlightLogSession.tla", :breaks ],
  "firmware/test/tla/FormationAlarm.cfg" => [ "FormationAlarm.tla", :holds ],
  "firmware/test/tla/FormationAlarmAsWas.cfg" => [ "FormationAlarm.tla", :breaks ],
  "firmware/test/tla/LevelAttribution.cfg" => [ "LevelAttribution.tla", :holds ],
  "firmware/test/tla/LevelAttributionCountFirst.cfg" => [ "LevelAttribution.tla", :breaks ],
  "firmware/test/tla/LevelAttributionFifo.cfg" => [ "LevelAttribution.tla", :holds ],
  "firmware/test/tla/LevelAttributionNoNewest.cfg" => [ "LevelAttribution.tla", :breaks ],
  "firmware/test/tla/LevelAttributionNoRecount.cfg" => [ "LevelAttribution.tla", :breaks ],
  "firmware/test/tla/LevelAttributionStatusFirst.cfg" => [ "LevelAttribution.tla", :breaks ],
  "firmware/test/tla/LevelAttributionUncounted.cfg" => [ "LevelAttribution.tla", :breaks ],
  "firmware/test/tla/Lr2021Receiver.cfg" => [ "Lr2021Receiver.tla", :holds ],
  "firmware/test/tla/Lr2021ReceiverAsWas.cfg" => [ "Lr2021Receiver.tla", :breaks ],
  "firmware/test/tla/Lr2021ReceiverNoLadder.cfg" => [ "Lr2021Receiver.tla", :breaks ],
  "firmware/test/tla/NoTxSign.cfg" => [ "NoTxSign.tla", :holds ],
  "firmware/test/tla/NoTxSignAsWas.cfg" => [ "NoTxSign.tla", :breaks ],
  "firmware/test/tla/PeerCall.cfg" => [ "PeerCall.tla", :holds ],
  "firmware/test/tla/PeerCallAsWas.cfg" => [ "PeerCall.tla", :breaks ],
  "firmware/test/tla/PeerCallTwoAsWas.cfg" => [ "PeerCall.tla", :breaks ],
  "firmware/test/tla/PeerLinkPair.cfg" => [ "PeerLinkPair.tla", :holds ],
  "firmware/test/tla/PeerLinkPairLiveness.cfg" => [ "PeerLinkPair.tla", :holds ],
  "firmware/test/tla/PeerLinkPairRace.cfg" => [ "PeerLinkPair.tla", :breaks ],
  "firmware/test/tla/PeerPairing.cfg" => [ "PeerPairing.tla", :holds ],
  "firmware/test/tla/PeerPairingLossy.cfg" => [ "PeerPairing.tla", :breaks ],
  "firmware/test/tla/PowerLife.cfg" => [ "PowerLife.tla", :holds ],
  "firmware/test/tla/PowerLifeAsWas.cfg" => [ "PowerLife.tla", :breaks ],
  "firmware/test/tla/PowerLifeBravo.cfg" => [ "PowerLife.tla", :holds ],
  "firmware/test/tla/PowerLifeBravoFault.cfg" => [ "PowerLife.tla", :holds ],
  "firmware/test/tla/PowerLifeGoButton.cfg" => [ "PowerLife.tla", :holds ],
  "firmware/test/tla/PowerLifeGoButtonFault.cfg" => [ "PowerLife.tla", :holds ],
  "firmware/test/tla/PowerLifeGoCableFault.cfg" => [ "PowerLife.tla", :breaks ],
  "firmware/test/tla/SixPackLevel.cfg" => [ "SixPackLevel.tla", :holds ],
  "firmware/test/tla/SixPackLevelNoExpiry.cfg" => [ "SixPackLevel.tla", :breaks ],
  "firmware/test/tla/SixPackLevelNoSecond.cfg" => [ "SixPackLevel.tla", :breaks ],
  "firmware/test/tla/StatusPush.cfg" => [ "StatusPush.tla", :holds ],
  "firmware/test/tla/StatusPushAsWas.cfg" => [ "StatusPush.tla", :breaks ],
  "firmware/test/tla/StatusPushEfb.cfg" => [ "StatusPush.tla", :holds ],
  "firmware/test/tla/StatusPushEfbAsWas.cfg" => [ "StatusPush.tla", :breaks ],
  "firmware/test/tla/UpdateFlow.cfg" => [ "UpdateFlow.tla", :holds ],
  "firmware/test/tla/UpdateFlowAloft.cfg" => [ "UpdateFlow.tla", :breaks ],
  "firmware/test/tla/UpdateFlowAsWas.cfg" => [ "UpdateFlow.tla", :breaks ],
  "firmware/test/tla/UpdateFlowHeldDrop.cfg" => [ "UpdateFlow.tla", :breaks ],
  "firmware/test/tla/UpdateFlowLastChunkDrop.cfg" => [ "UpdateFlow.tla", :holds ],
  "firmware/test/tla/UpdateFlowUntrusted.cfg" => [ "UpdateFlow.tla", :holds ],
  "firmware/test/tla/UtcAnchor.cfg" => [ "UtcAnchor.tla", :holds ],
  "firmware/test/tla/UtcAnchorAsWas.cfg" => [ "UtcAnchor.tla", :breaks ],
  "firmware/test/tla/UtcAnchorSlowDrift.cfg" => [ "UtcAnchor.tla", :holds ],
  "firmware/test/tla/UtcAnchorSlowDriftAsWas.cfg" => [ "UtcAnchor.tla", :breaks ],
  "server/test/tla/ActivationNotices.cfg" => [ "ActivationNotices.tla", :holds ],
  "server/test/tla/ActivationNoticesAsWas.cfg" => [ "ActivationNotices.tla", :breaks ],
  "server/test/tla/AircraftPage.cfg" => [ "AircraftPage.tla", :holds ],
  "server/test/tla/AircraftPageAsWas.cfg" => [ "AircraftPage.tla", :breaks ],
  "server/test/tla/AircraftPageNoCheck.cfg" => [ "AircraftPage.tla", :breaks ],
  "server/test/tla/AircraftPageNoOpened.cfg" => [ "AircraftPage.tla", :breaks ],
  "server/test/tla/AircraftPageNoPush.cfg" => [ "AircraftPage.tla", :breaks ],
  "server/test/tla/AircraftPageOldFirmware.cfg" => [ "AircraftPage.tla", :holds ],
  "server/test/tla/FirmwareChannel.cfg" => [ "FirmwareChannel.tla", :holds ],
  "server/test/tla/FirmwareChannelAsWas.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoAdopt.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoCable.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoChoice.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoHop.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoPending.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoRecord.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoTime.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoTrack.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwareChannelNoWait.cfg" => [ "FirmwareChannel.tla", :breaks ],
  "server/test/tla/FirmwarePage.cfg" => [ "FirmwarePage.tla", :holds ],
  "server/test/tla/FirmwarePageAsWas.cfg" => [ "FirmwarePage.tla", :breaks ],
  "server/test/tla/FirmwareStretch.cfg" => [ "FirmwareStretch.tla", :holds ],
  "server/test/tla/FirmwareStretchAsWas.cfg" => [ "FirmwareStretch.tla", :breaks ],
  "server/test/tla/FirmwareStretchNoGuard.cfg" => [ "FirmwareStretch.tla", :breaks ],
  "server/test/tla/FirmwareStretchNoKeep.cfg" => [ "FirmwareStretch.tla", :breaks ],
  "server/test/tla/FirmwareStretchNoNewest.cfg" => [ "FirmwareStretch.tla", :breaks ],
  "server/test/tla/FirmwareStretchNoOrder.cfg" => [ "FirmwareStretch.tla", :breaks ],
  "server/test/tla/ScreenTest.cfg" => [ "ScreenTest.tla", :holds ],
  "server/test/tla/ScreenTestAsWas.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestFirmwareOnly.cfg" => [ "ScreenTest.tla", :holds ],
  "server/test/tla/ScreenTestNoCount.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestNoEnded.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestNoGranted.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestNoPress.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestNoSettle.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestNoShown.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/ScreenTestOldFirmware.cfg" => [ "ScreenTest.tla", :holds ],
  "server/test/tla/ScreenTestOldFirmwareDrop.cfg" => [ "ScreenTest.tla", :holds ],
  "server/test/tla/ScreenTestStaleStep.cfg" => [ "ScreenTest.tla", :breaks ],
  "server/test/tla/SetupNotices.cfg" => [ "SetupNotices.tla", :holds ],
  "server/test/tla/SetupNoticesAsWas.cfg" => [ "SetupNotices.tla", :breaks ],
  "server/test/tla/SetupNoticesNoConnect.cfg" => [ "SetupNotices.tla", :breaks ],
  "server/test/tla/SetupNoticesNoDrop.cfg" => [ "SetupNotices.tla", :breaks ],
  "server/test/tla/SetupNoticesNoPhone.cfg" => [ "SetupNotices.tla", :breaks ],
  "server/test/tla/SetupNoticesNoTango.cfg" => [ "SetupNotices.tla", :breaks ],
  "server/test/tla/TangoPairing.cfg" => [ "TangoPairing.tla", :holds ],
  "server/test/tla/TangoPairingAsWas.cfg" => [ "TangoPairing.tla", :breaks ],
  "server/test/tla/TangoPairingNoOld.cfg" => [ "TangoPairing.tla", :breaks ],
  "server/test/tla/TangoPairingNoReread.cfg" => [ "TangoPairing.tla", :breaks ],
  "server/test/tla/UnitNotices.cfg" => [ "UnitNotices.tla", :holds ],
  "server/test/tla/UnitNoticesAsWas.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoBattery.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoClaims.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoEverywhere.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoFetch.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoLanding.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitNoticesNoTango.cfg" => [ "UnitNotices.tla", :breaks ],
  "server/test/tla/UnitReportingBravo.cfg" => [ "UnitReporting.tla", :holds ],
  "server/test/tla/UnitReportingBravoChannel.cfg" => [ "UnitReporting.tla", :holds ],
  "server/test/tla/UnitReportingBravoChannelAsWas.cfg" => [ "UnitReporting.tla", :breaks ],
  "server/test/tla/UnitReportingBravoLastSeen.cfg" => [ "UnitReporting.tla", :holds ],
  "server/test/tla/UnitReportingBravoLastSeenAsWas.cfg" => [ "UnitReporting.tla", :breaks ],
  "server/test/tla/UnitReportingGoChannel.cfg" => [ "UnitReporting.tla", :holds ],
  "server/test/tla/UnitReportingGoChannelAsWas.cfg" => [ "UnitReporting.tla", :breaks ]
}

def tlc_outcome(jar, folder, spec, config, workers:, fast_startup: false)
  output, = Dir.mktmpdir do |scratch|
    meta = File.join(scratch, "meta")
    tmp = File.join(scratch, "tmp")
    Dir.mkdir(meta)
    Dir.mkdir(tmp)
    jvm = [ "java", "-Djava.io.tmpdir=#{tmp}", "-XX:+UseParallelGC", "-XX:ParallelGCThreads=#{workers}" ]
    jvm << "-XX:TieredStopAtLevel=1" if fast_startup
    Open3.capture2e(*jvm, "-cp", jar, "tlc2.TLC", "-workers", workers.to_s, "-cleanup",
                    "-metadir", meta, "-config", config, spec, chdir: folder)
  end
  classify(output)
end

def native_outcome(checker, folder, spec, config, workers:)
  output, = Open3.capture2e(checker, "-workers", workers.to_s, "-config", config, spec, chdir: folder)
  classify(output)
end

def classify(output)
  if output.include?("Model checking completed. No error has been found.") then :holds
  elsif output.match?(/is violated|was violated|were violated/) then :breaks
  else output
  end
end

def outcome(checker, folder, spec, config, workers:, fast_startup: false)
  if checker.end_with?(".jar")
    tlc_outcome(checker, folder, spec, config, workers:, fast_startup:)
  else
    native_outcome(checker, folder, spec, config, workers:)
  end
end

def heavy_config?(config, expected)
  expected == :holds || File.read(File.join(ROOT, config)).match?(/^\s*PROPERTIES\b/)
end

checker = File.expand_path(ARGV.fetch(0) { abort USAGE })
folders = ARGV.drop(1).map { |folder| File.expand_path(folder) }
abort USAGE if folders.empty?
configs = folders.flat_map do |folder|
  Dir.children(folder).grep(/\.cfg\z/).sort.map { |config| File.join(folder, config).delete_prefix("#{ROOT}/") }
end
unchecked = configs - EXPECTED.keys
abort "FAIL: no expected outcome for #{unchecked.join(', ')}" if unchecked.any?

cpus = Etc.nprocessors
heavy_workers = configs.size == 1 ? cpus : [ cpus / 2, 1 ].max
heavy = configs.to_h { |config| [ config, heavy_config?(config, EXPECTED.fetch(config).last) ] }
ordered = configs.each_with_index.sort_by { |config, index| [ heavy.fetch(config) ? 0 : 1, index ] }

mutex = Thread::Mutex.new
available = Thread::ConditionVariable.new
free_cores = cpus
results = Array.new(configs.size)

threads = ordered.map do |config, index|
  spec, = EXPECTED.fetch(config)
  is_heavy = heavy.fetch(config)
  workers = is_heavy ? heavy_workers : 1
  mutex.synchronize do
    available.wait(mutex) while free_cores < workers
    free_cores -= workers
  end
  Thread.new do
    results[index] = outcome(checker, File.join(ROOT, File.dirname(config)), spec, File.basename(config),
                             workers:, fast_startup: !is_heavy)
  ensure
    mutex.synchronize do
      free_cores += workers
      available.broadcast
    end
  end
end
threads.each(&:join)

failed = configs.each_with_index.filter_map do |config, index|
  _, expected = EXPECTED.fetch(config)
  found = results[index]
  warn found.is_a?(Symbol) ? "#{config}: #{found}" : "#{config}: checker did not finish\n#{found}"
  config unless found == expected
end
abort "FAIL: #{failed.join(', ')} did not end as expected" if failed.any?
warn "OK: every model holds, and every configuration of the code as it was breaks."

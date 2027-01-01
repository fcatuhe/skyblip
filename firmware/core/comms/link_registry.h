// clang-format off
#ifndef SKYBLIP_CORE_COMMS_LINK_REGISTRY_H
#define SKYBLIP_CORE_COMMS_LINK_REGISTRY_H

#include <cstddef>
#include <cstdint>

namespace skyblip::link {

constexpr uint32_t kCommandKey = 0;

enum class Command : uint8_t {
    Acknowledgement = 0,
    Get = 1,
    Config = 2,
    Defaults = 3,
    Set = 4,
    Status = 5,
    Timing = 6,
    Flash = 7,
    Radio = 8,
    Diagnostics = 9,
    Update = 10,
    Dfu = 11,
    Recovery = 12,
    PowerOff = 13,
    Challenge = 14,
    Register = 15,
    Registration = 16,
    Unlock = 17,
    List = 18,
    Read = 19,
    Erase = 20,
    Log = 21,
    Session = 22,
    Chunk = 23,
    GnssColdStart = 24,
    Ownship = 25,
    Observation = 26,
    Health = 27,
    PeerClaim = 28,
    Capture = 29,
    BrowserChallenge = 30,
    TrustBrowser = 31,
    Browsers = 32,
    Browser = 33,
    ForgetBrowser = 34,
    InstallReport = 35,
    Protocols = 36,
    Attest = 37,
    Attestation = 38,
    Identity = 39,
    Pair = 40,
    AircraftList = 41,
    Aircraft = 42,
    StationStatus = 43,
};

enum class Reason : uint8_t {
    Confirm = 0,
    ConfirmDfu = 1,
    ConfirmRecovery = 2,
    ConfirmPowerOff = 3,
    ConfirmGnssColdStart = 4,
    ConfirmEraseLog = 5,
    ConfirmRegister = 6,
    Cancelled = 7,
    Expired = 8,
    InFlight = 9,
    LowPower = 10,
    Claimed = 11,
    NoCommand = 12,
    UnknownCommand = 13,
    NoVersion = 14,
    Older = 15,
    NothingStaged = 16,
    NotApproved = 17,
    WrongKey = 18,
    NoStatistics = 19,
    Install = 20,
    Dfu = 21,
    Recovery = 22,
    PowerOff = 23,
    EraseLog = 24,
    GnssColdStart = 25,
    Unlock = 26,
    Keyless = 27,
    NoSession = 28,
    BadSignature = 29,
    SmallMtu = 30,
    Flash = 31,
    Invalid = 32,
    OutOfRange = 33,
    UnknownLog = 34,
    NoDiagnostics = 35,
    NoStorage = 36,
    Busy = 37,
    FlightsOnly = 38,
    ReadFailed = 40,
    Erased = 41,
    PromptPending = 42,
    RefusedOnDevice = 43,
    ConfirmCapture = 44,
    Capture = 45,
    Capturing = 46,
    NotCapturing = 47,
    Trusted = 48,
    Untrusted = 49,
    Forgotten = 50,
    UnknownBrowser = 51,
    NotOwnTransponder = 52,
    SetOnGo = 53,
    ConfirmPair = 54,
    Pair = 55,
    Paired = 56,
    NotFound = 57,
    PhonesConnected = 58,
    NarrowLink = 59,
    NoAnswer = 60,
    LinkLost = 61,
    UnknownProtocol = 62,
    WindowClosed = 63,
    NotOwnFlarm = 64,
    Alarm = 65,
    AircraftChanged = 66,
    AircraftFull = 67,
    AircraftTaken = 68,
};

enum class Capability : uint8_t {
    StationStatus = 0,
    Diagnostics = 1,
    Protocols = 2,
    Browsers = 3,
    Capture = 4,
    Pairing = 5,
    AircraftList = 6,
    FlightLog = 7,
    Nmea = 8,
    Recovery = 9,
    PowerOff = 10,
    GnssColdStart = 11,
    WifiUpdate = 12,
};

enum class WifiJoinError : uint8_t {
    None = 0,
    Failed = 1,
    WrongPassword = 2,
    TimedOut = 3,
    NotFound = 4,
    NoAddress = 5,
};

namespace acknowledgement_key {
enum : uint32_t {
    kAcknowledge = 1,
    kPending = 2,
    kReason = 3,
    kBy = 4,
};
}

namespace config_key {
enum : uint32_t {
    kVersion = 1,
    kAddress = 2,
    kAddressMappingTable = 3,
    kAircraftType = 4,
    kUnits = 7,
    kCallsign = 8,
    kBatteryOffsetMv = 9,
    kFrequencyTrimE1Ppm = 10,
    kAircraftAddress = 11,
    kAlarm = 12,
    kAlarmFromGo = 13,
    kAnnunciatorFitted = 14,
    kPairedTag = 15,
    kFlarmId = 16,
    kPanelDrive = 17,
    kPowerSwitch = 18,
    kFirmwareChannel = 19,
    kFirmwareChannelAt = 20,
    kPlot = 21,
    kModeS = 22,
    kAircraftCount = 23,
    kAircraftInUse = 24,
    kAircraftRevision = 25,
    kEditAircraft = 26,
    kAddAircraft = 27,
    kUseAircraft = 28,
    kDeleteAircraft = 29,
    kAircraftUsedBefore = 30,
    kStationName = 31,
    kWifiSsid = 32,
    kWifiPassphrase = 33,
    kRelayMode = 34,
    kFeedSource = 35,
    kOgnHost = 36,
    kOgnPort = 37,
    kAdsbfiHost = 38,
    kAdsbfiPort = 39,
    kAntennaGainCentiDbd = 40,
    kCableLossCentiDb = 41,
};
}

namespace status_key {
enum : uint32_t {
    kFlight = 1,
    kUpload = 2,
    kBatteryPercent = 3,
    kCharging = 4,
    kPowerLevel = 5,
    kWentDarkFlat = 6,
    kBravo = 8,
    kOwnTransponder = 9,
    kOwnTransponderCallsign = 10,
    kOwnTransponderCategory = 11,
    kNoTx = 12,
    kOwnFlarm = 13,
    kCharged = 14,
    kScreenTest = 15,
    kAircraftRevision = 16,
    kScreenReference = 17,
    kScreenDrives = 18,
};
}

namespace timing_key {
enum : uint32_t {
    kPart = 1,
    kMore = 2,
    kPpsUs = 3,
    kPpsWorstUs = 4,
    kPpsSamples = 5,
    kDwellUs = 6,
    kDwellWorstUs = 7,
    kDwellSamples = 8,
    kHoldoverEvents = 9,
    kMissed = 10,
    kRefused = 11,
    kSwitchHopUs = 12,
    kSwitchToOBandUs = 13,
    kSwitchToMBandUs = 14,
    kLateDwells = 15,
};
}

namespace flash_key {
enum : uint32_t {
    kWritable = 1,
    kRequests = 2,
    kWrites = 3,
    kForced = 4,
    kWorstWaitMs = 5,
    kPending = 6,
    kBudgetMs = 7,
    kBoundMs = 8,
};
}

namespace diagnostics_key {
enum : uint32_t {
    kGroup = 1,
    kPart = 2,
    kMore = 3,
    kUptimeS = 4,
    kReset = 5,
    kLinkDrops = 6,
    kNoiseDbm = 7,
    kDutyPermille = 8,
    kRxOk = 9,
    kRxBad = 10,
    kRxWait = 11,
    kRxType = 12,
    kRxUnframed = 13,
    kRxMiskeyed = 14,
    kRxNoise = 15,
    kRxNamed = 16,
    kTxOk = 17,
    kTxLost = 18,
    kTxNamed = 19,
    kTxKeyedUs = 20,
    kTxSpanUs = 21,
    kRangeRefused = 22,
    kDio1Armed = 23,
    kDio1Edges = 24,
    kDio1Missed = 25,
    kTracked = 26,
    kAlarm = 27,
    kFixes = 28,
    kValid = 29,
    kBaud = 30,
    kConfig = 31,
    kRaises = 32,
    kRaiseFallbacks = 33,
    kSolutionPhaseMs = 34,
    kOverruns = 35,
    kIdentified = 36,
    kFirmware = 37,
    kReject = 38,
    kRejected = 39,
    kResidualM = 40,
    kCellMv = 41,
    kPercent = 42,
    kBatteryValid = 43,
    kCharging = 44,
    kPowerLevel = 45,
    kSupplyWarnings = 46,
    kImplausible = 47,
    kDieTemperatureC = 48,
    kCharge = 49,
    kChargeWarnings = 50,
    kFrames = 51,
    kFrameRateHz = 52,
    kDropped = 54,
    kRearms = 55,
    kResets = 56,
    kCommandErrors = 57,
    kErrors = 58,
    kRssiDbm = 59,
    kCrc = 60,
    kUnsupported = 61,
    kFolded = 62,
    kAircraft = 63,
    kTxHeldForB5 = 64,
    kRxStatus = 65,
    kUplinkStale = 66,
    kTxGivenUp = 67,
    kTxDeferred = 68,
    kTxForced = 69,
    kTxBusyMissed = 70,
    kArmed = 71,
    kProfile = 72,
    kSession = 73,
    kRecords = 74,
    kRecordsDropped = 75,
    kSectors = 76,
    kKeepsS = 77,
    kTakesSectors = 78,
    kEvictsFlights = 79,
    kKeepsFullS = 80,
    kKeepsPowerRunS = 81,
    kUplinkFrames = 82,
    kUplinkBad = 83,
    kUplinkTargets = 84,
    kFormats = 85,
    kTransponders = 86,
    kModeS = 87,
    kModeSAltitude = 88,
    kUnmatched = 89,
    kTxHeldForFix = 90,
    kTxRedrawnForFix = 91,
    kReceiverRecoveries = 92,
    kLinkDropReason = 94,
    kNoTx = 95,
    kIrqArmed = 96,
    kFailedWrites = 97,
    kReceiverBand = 98,
    kKeepsModeSS = 99,
};
}

namespace update_key {
enum : uint32_t {
    kImage = 1,
    kFrom = 2,
    kTo = 3,
    kSettings = 4,
    kSwapPowered = 5,
    kImu = 6,
    kImuDigest = 7,
    kDowngrade = 8,
    kKey = 9,
    kBootloaderKeys = 11,
    kPanel = 12,
};
}

namespace update_bytes {
constexpr size_t kImuDigest = 8;
constexpr size_t kKey = 4;
constexpr size_t kPanel = 21;
}

namespace dfu_key {
enum : uint32_t {
    kVersion = 1,
};
}

namespace challenge_key {
enum : uint32_t {
    kNonce = 1,
    kServerKeyId = 2,
};
}

namespace challenge_bytes {
constexpr size_t kNonce = 16;
constexpr size_t kServerKeyId = 4;
}

namespace register_key {
enum : uint32_t {
    kServerNonce = 1,
    kSignature = 2,
};
}

namespace register_bytes {
constexpr size_t kServerNonce = 16;
constexpr size_t kSignature = 64;
}

namespace registration_key {
enum : uint32_t {
    kDeviceId = 1,
    kPublicKey = 2,
    kVersion = 3,
    kServerKeyId = 4,
    kRelease = 5,
    kSignature = 6,
    kProduct = 7,
    kVariant = 8,
    kBluetoothTag = 9,
};
}

namespace registration_bytes {
constexpr size_t kDeviceId = 8;
constexpr size_t kPublicKey = 32;
constexpr size_t kServerKeyId = 4;
constexpr size_t kSignature = 64;
}

namespace unlock_key {
enum : uint32_t {
    kSerial = 1,
    kSignature = 2,
};
}

namespace unlock_bytes {
constexpr size_t kSignature = 64;
}

namespace list_key {
enum : uint32_t {
    kLog = 1,
    kIndex = 2,
};
}

namespace read_key {
enum : uint32_t {
    kLog = 1,
    kSession = 2,
    kFrom = 3,
    kCount = 4,
};
}

namespace erase_key {
enum : uint32_t {
    kLog = 1,
};
}

namespace log_key {
enum : uint32_t {
    kLog = 1,
    kAcknowledge = 2,
    kReason = 3,
    kSessions = 4,
    kTruncated = 5,
};
}

namespace session_key {
enum : uint32_t {
    kLog = 1,
    kIndex = 2,
    kOf = 3,
    kSession = 4,
    kRecords = 5,
    kClosed = 6,
    kTruncated = 7,
    kFirst = 8,
    kRecording = 9,
};
}

namespace chunk_key {
enum : uint32_t {
    kLog = 1,
    kSession = 2,
    kFrom = 3,
    kEndsSession = 4,
    kRecords = 5,
};
}

namespace ownship_key {
enum : uint32_t {
    kAircraftType = 1,
    kWidth = 2,
    kHotSpot = 3,
    kRows = 4,
};
}

namespace observation_key {
enum : uint32_t {
    kAddress = 1,
    kBootEpoch = 2,
    kSequence = 3,
    kAtS = 4,
    kIntoMs = 5,
    kLatitude1e7 = 6,
    kLongitude1e7 = 7,
    kAltitudeM = 8,
    kAltitudeAgeMs = 9,
    kPressureAltitudeFt = 10,
    kPressureAltitudeAgeMs = 11,
    kSpeedQ = 12,
    kTrackC9 = 13,
    kSpeedAgeMs = 14,
    kClimbE8 = 15,
    kClimbSource = 16,
    kClimbAgeMs = 17,
    kFlightState = 18,
    kFlightStateAgeMs = 19,
    kAircraftCategory = 20,
    kAdsbVersion = 21,
    kGva = 22,
    kCallsign = 23,
    kCallsignHeardS = 24,
    kRssiDbm = 25,
    kAddressMappingTable = 26,
};
}

namespace health_key {
enum : uint32_t {
    kProtocolVersion = 1,
    kBootEpoch = 2,
    kListening = 3,
    kUtcValid = 4,
    kLastSequence = 5,
    kAircraftAddressSet = 6,
    kExportReference = 11,
    kPaired = 12,
    kOwnTransponder = 13,
    kOwnTransponderCallsign = 14,
    kOwnTransponderCategory = 15,
    kFirmware = 16,
    kBatteryPercent = 17,
    kCharging = 18,
    kPowerLevel = 19,
    kFrameRateHz = 20,
    kDismissedAnnouncement = 21,
    kGnssStage = 22,
    kSatellites = 23,
    kUtcSource = 24,
    kLatitude1e7 = 25,
    kLongitude1e7 = 26,
    kPositionAgeMs = 27,
    kAltitudeM = 28,
    kSpeedQ = 29,
    kTrackC9 = 30,
    kCharged = 31,
    kPowerOff = 32,
    kUtcS = 33,
    kAltitudeMslM = 34,
    kHdopE2 = 35,
    kVdopE2 = 36,
    kFlightState = 37,
};
}

namespace peer_claim_key {
enum : uint32_t {
    kBootEpoch = 1,
    kAtS = 2,
    kIntoMs = 3,
    kLatitude1e7 = 4,
    kLongitude1e7 = 5,
    kPositionAgeMs = 6,
    kAltitudeHaeMm = 7,
    kAltitudeHaeAgeMs = 8,
    kPressureAltitudeMm = 9,
    kPressureAltitudeAgeMs = 10,
    kAircraftAddress = 11,
    kPaired = 18,
    kAlarm = 19,
    kAnnouncing = 20,
    kAnnouncement = 21,
    kUndismissed = 22,
    kPowerOff = 23,
    kBacklightPermille = 24,
};
}

namespace capture_key {
enum : uint32_t {
    kProfile = 1,
};
}

namespace browser_challenge_key {
enum : uint32_t {
    kNonce = 1,
};
}

namespace browser_challenge_bytes {
constexpr size_t kNonce = 16;
}

namespace trust_browser_key {
enum : uint32_t {
    kKey = 1,
    kSignature = 2,
    kLabel = 3,
};
}

namespace trust_browser_bytes {
constexpr size_t kKey = 32;
constexpr size_t kSignature = 64;
}

namespace trust_browser_signed_over {
constexpr char kSignature[] = "skyblip:browser:v1";
}

namespace browsers_key {
enum : uint32_t {
    kIndex = 1,
};
}

namespace browser_key {
enum : uint32_t {
    kIndex = 1,
    kCount = 2,
    kId = 3,
    kLabel = 4,
};
}

namespace browser_bytes {
constexpr size_t kId = 8;
}

namespace forget_browser_key {
enum : uint32_t {
    kId = 1,
};
}

namespace forget_browser_bytes {
constexpr size_t kId = 8;
}

namespace install_report_key {
enum : uint32_t {
    kCheck = 1,
    kSwap = 2,
    kRequestError = 3,
    kBoots = 4,
    kProbationBoots = 5,
    kProof = 6,
    kReset = 7,
    kLandedCheck = 8,
    kStagedKey = 9,
};
}

namespace install_report_bytes {
constexpr size_t kStagedKey = 4;
}

namespace protocols_key {
enum : uint32_t {
    kAdsbVersion = 1,
    kAdslVersion = 2,
    kAlptasVersion = 3,
};
}

namespace attest_key {
enum : uint32_t {
    kServerNonce = 1,
};
}

namespace attest_bytes {
constexpr size_t kServerNonce = 16;
}

namespace attestation_key {
enum : uint32_t {
    kProduct = 1,
    kVariant = 2,
    kVersion = 3,
    kRelease = 4,
    kDeviceId = 5,
    kSignature = 6,
};
}

namespace attestation_bytes {
constexpr size_t kDeviceId = 8;
constexpr size_t kSignature = 64;
}

namespace identity_key {
enum : uint32_t {
    kProduct = 1,
    kVariant = 2,
    kVersion = 3,
    kRelease = 4,
    kDeviceId = 5,
    kBluetoothTag = 6,
    kUsbLink = 7,
    kCapabilities = 8,
};
}

namespace identity_bytes {
constexpr size_t kDeviceId = 8;
}

namespace pair_key {
enum : uint32_t {
    kTag = 1,
};
}

namespace aircraft_list_key {
enum : uint32_t {
    kIndex = 1,
};
}

namespace aircraft_key {
enum : uint32_t {
    kIndex = 1,
    kAircraftCount = 2,
    kAircraftRevision = 3,
    kAircraftType = 4,
    kCallsign = 5,
    kAircraftAddress = 6,
    kFlarmId = 7,
};
}

namespace station_status_key {
enum : uint32_t {
    kRelay = 1,
    kPowerLevel = 2,
    kExternalPower = 3,
    kCharging = 4,
    kBatteryPercent = 5,
    kWifi = 6,
    kWifiJoinError = 7,
    kWifiRssiDbm = 8,
    kFeedSource = 9,
    kOgnConnected = 10,
    kAdsbfiConnected = 11,
    kFeedError = 12,
    kGnssFix = 13,
    kSatellites = 14,
    kPpsLocked = 15,
    kRadioHealthy = 16,
    kAirtimeLeft = 17,
    kAirtimePermille = 18,
    kListFresh = 19,
    kListAgeS = 20,
    kAircraftCount = 21,
    kUpdateStage = 22,
    kUpdateProgressPercent = 23,
    kUpdateCheckedSAgo = 24,
};
}

namespace defaults_key = config_key;

namespace set_key = config_key;

namespace radio_key = diagnostics_key;

constexpr uint64_t host_keys(Command command) {
    switch (command) {
        case Command::Acknowledgement:
        case Command::Get:
        case Command::Config:
        case Command::Defaults:
        case Command::Status:
        case Command::Timing:
        case Command::Flash:
        case Command::Radio:
        case Command::Diagnostics:
        case Command::Update:
        case Command::Recovery:
        case Command::PowerOff:
        case Command::Challenge:
        case Command::Registration:
        case Command::Log:
        case Command::Session:
        case Command::Chunk:
        case Command::GnssColdStart:
        case Command::Observation:
        case Command::Health:
        case Command::BrowserChallenge:
        case Command::Browser:
        case Command::InstallReport:
        case Command::Protocols:
        case Command::Attestation:
        case Command::Identity:
        case Command::Aircraft:
        case Command::StationStatus:
            return 0x1;
        case Command::Set:
            return 0x3FFFFFFFF9F;
        case Command::Dfu:
        case Command::Erase:
        case Command::Capture:
        case Command::Browsers:
        case Command::ForgetBrowser:
        case Command::Attest:
        case Command::Pair:
        case Command::AircraftList:
            return 0x3;
        case Command::Register:
        case Command::Unlock:
        case Command::List:
            return 0x7;
        case Command::Read:
        case Command::Ownship:
            return 0x1F;
        case Command::PeerClaim:
            return 0x1FC0FFF;
        case Command::TrustBrowser:
            return 0xF;
    }
    return 0;
}

constexpr uint64_t kSkypostConfigKeys = 0x3FF80000000;

}

#endif

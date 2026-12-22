#pragma once

#include <cstddef> // for std::size_t
#include <cstdint> // for uint32_t
#include <string>

#include "BuildInfo.h"
#include "ILightState.h"
#include "OtaDependencies.h"

// Longest error text the updater reports (install and check errors alike).
constexpr std::size_t MAX_REPORTED_ERROR_LENGTH = 64;

enum class LastInstallResult
{
    None, // no install attempted since boot
    Failed,
    NoUpdate,
    Succeeded
};

// How long ago an event happened, in whole seconds since it completed, and
// when (UTC) if the lamp knows the real time. happened is false if there was
// no such event since boot.
struct EventAge
{
    bool happened = false;
    uint64_t agoSeconds = 0;
    // True if happened and the lamp has a plausible real time (FR-008,
    // FR-010); atEpochSeconds is then the event's UTC time in seconds since
    // 1970, derived as the real time now minus agoSeconds.
    bool atKnown = false;
    int64_t atEpochSeconds = 0;
};

// Outcome of the last install attempt since boot, kept in RAM only. A check
// that installs nothing leaves it unchanged; only the next attempt replaces it.
struct LastInstall
{
    static constexpr std::size_t MAX_ERROR_LENGTH = MAX_REPORTED_ERROR_LENGTH;

    LastInstallResult result = LastInstallResult::None;
    // The installer's reason if result is Failed, else empty. At most
    // MAX_ERROR_LENGTH characters of printable ASCII other than '"' and '\';
    // every other character is replaced by '?', so it can be written into
    // JSON as it is.
    std::string error;
    // Filled by getUpdateStatus().
    EventAge age;
};

// How the last update check since boot ended, automatic or manual
// (specs/002-ota-check-observability/data-model.md, CheckRecord).
enum class CheckResult
{
    None,           // no check since boot
    FetchFailed,    // version.txt could not be fetched
    InvalidVersion, // version.txt is not a plain release version
    UpToDate,       // valid, but not an update for the running firmware
    UpdateFound     // an update; reported even if the install was postponed or failed
};

// The last update check since boot, kept in RAM only. A status query is not a
// check and never changes it.
struct LastCheck
{
    CheckResult result = CheckResult::None;
    // The version source's reason if result is FetchFailed, else empty.
    // Shortened and sanitized like LastInstall::error.
    std::string error;
    // FetchFailed checks in a row, manual or automatic; 0 after any other
    // outcome.
    uint32_t consecutiveFailures = 0;
    // Filled by getUpdateStatus().
    EventAge age;
};

// An update that an automatic check found while the lights were on, waiting
// for them to be switched off (data-model.md, WaitingUpdate). Kept in RAM only.
struct WaitingUpdate
{
    bool waiting = false;
    // The release version the check found (a valid release, at most
    // ReleaseVersion::MAX_LENGTH characters); empty unless waiting. The
    // install gets the newest published release, which may be later.
    std::string version;
};

struct OtaStatus
{
    std::string currentVersion;
    std::string availableVersion;
    bool updateAvailable;
    bool querySucceeded;
    // True if availableVersion is a release version (plain MAJOR.MINOR.PATCH).
    // False if the query failed, or if version.txt was invalid (constitution
    // Principle II): then updateAvailable is false too.
    bool availableValid;
    // Stored, not live: reported even if the query failed.
    LastInstall lastInstall;
    LastCheck lastCheck;
    // Whole seconds until the next automatic check is due; 0 if it is due
    // now, or before the first one (data-model.md, Schedule.nextCheckInMs).
    uint32_t nextCheckInSeconds = 0;
    WaitingUpdate waitingUpdate;
};

class OtaUpdater
{
public:
    OtaUpdater(
        const BuildInfo &buildInfo,
        const char *firmwareUrl,
        IVersionSource &versionSource,
        IFirmwareInstaller &firmwareInstaller,
        IClock &clock,
        const IWallClock &wallClock,
        const ILightState &lights,
        IInstallListener &installListener,
        uint32_t checkIntervalMs,
        uint32_t retryBaseMs);

    // Called on every pass of the loop: runs an automatic check when one is
    // due, else installs a waiting update once the lights are off.
    void tick();
    // Runs a check at once (POST /ota/check-now) and installs an update at
    // once, lights on or off; doesn't move the automatic schedule.
    void checkForUpdateNow();

    const char *getCurrentFirmwareVersion() const;
    OtaStatus getUpdateStatus();

private:
    // One update check: fetch version.txt, record the outcome, install an
    // update. An automatic check postpones the install while the lights are
    // on, unless an update is already waiting (data-model.md, state transitions).
    void checkForUpdate(bool automatic);

    // Installs the newest published release, records the outcome and clears
    // a waiting update.
    void install();

    bool fetchAvailableVersion(std::string &availableVersion);

    // True if `availableVersion` (from version.txt) is a release version that
    // should replace the running firmware: strictly newer than a running
    // release, or any release if the running firmware is not a release.
    bool isUpdate(const std::string &availableVersion) const;

    // Adds the time since the last call to the 64-bit uptime. Called on every
    // entry from the loop and the web server, so no gap reaches 2^32 ms.
    void refreshUptime();

    // Replaces the last check record with `result`, at the current uptime.
    void recordCheck(CheckResult result, const std::string &error = "");

    // Wait after an automatic check that ended as the last check record says:
    // the retry wait after a failure, else the interval.
    uint32_t waitAfterAutomaticCheck() const;

    // Milliseconds until the next automatic check is due; 0 if due now.
    uint32_t nextCheckInMs() const;

    // Age of an event that happened at uptime `atMs`, if it happened at all,
    // and its UTC time if `timeKnown` (then `utcNow` is the real time now).
    EventAge ageOf(bool happened, uint64_t atMs, bool timeKnown, int64_t utcNow) const;

    // dependency-injected; not owned
    const BuildInfo &_buildInfo;
    const char *_firmwareUrl;
    IVersionSource &_versionSource;
    IFirmwareInstaller &_firmwareInstaller;
    IClock &_clock;
    const IWallClock &_wallClock;
    const ILightState &_lights;
    IInstallListener &_installListener; // told before each install (FR-016a of spec 003)

    uint32_t _checkIntervalMs;
    uint32_t _retryBaseMs; // first retry wait after a failed automatic check

    // Earliest real time accepted as plausible: the build time, if known
    // (research R5).
    int64_t _plausibilityFloor;

    // Automatic schedule (data-model.md, Schedule). 32-bit wrap-safe: the
    // waits are at most the interval. Manual checks change none of these.
    bool _firstCheckDone = false;  // the first tick() checks at once
    uint32_t _lastAutoCheckMs = 0; // clock when the last automatic check started
    uint32_t _waitMs = 0;          // wait after _lastAutoCheckMs until the next one

    // Milliseconds since construction, without the 2^32 ms wrap of
    // IClock::millis() (data-model.md, "Event times").
    uint64_t _uptimeMs = 0;
    uint32_t _lastSeenMs;

    LastInstall _lastInstall;
    uint64_t _lastInstallAtMs = 0;

    LastCheck _lastCheck;
    uint64_t _lastCheckAtMs = 0;

    WaitingUpdate _waitingUpdate;
};
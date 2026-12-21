#pragma once

#include <cstdint>

#include "BrokerSettings.h"
#include "BrokerSettingsDependencies.h"
#include "IClock.h"

// What a submit did (contracts/core-boundaries.md). In every case but Saved
// the settings and the revision stay as they were.
enum class SubmitOutcome
{
    Saved,        // written; revision changed
    Unchanged,    // same as stored: nothing written, retry request counted
    Invalid,      // rejected by validation; `message` says why
    TooSoon,      // less than 10 s since the last save or retry request
    LimitReached, // 20 writes since power-on
    StorageFailed // the write didn't complete
};

struct SubmitResult
{
    SubmitOutcome outcome;
    const char *message; // the validation message when Invalid, else nullptr
};

// Owns the broker settings in RAM; the only code that reads or writes the
// storage (specs/003-home-assistant-integration, data-model.md "Merging",
// "Save limits", "Revision"). Owns neither dependency.
class BrokerSettingsService
{
public:
    static constexpr std::uint32_t MIN_SAVE_INTERVAL_MS = 10000;
    static constexpr std::uint32_t MAX_WRITES_PER_BOOT = 20;

    BrokerSettingsService(ISettingsStorage &storage, const IClock &clock);

    // Reads, decodes and validates the stored record.
    void load();

    // Validates and merges the form with the stored settings, then applies
    // the save limits.
    SubmitResult submit(const SettingsForm &form);

    SettingsState state() const;
    // Meaningful only when state() is Valid.
    const BrokerSettings &settings() const;
    // Changes only when the settings state or contents change.
    std::uint32_t revision() const;
    // Changes on each Unchanged submit: the link then attempts at once.
    std::uint32_t retryRequests() const;
    // For the settings page: never the password.
    SettingsView view() const;

private:
    ISettingsStorage &_storage;
    const IClock &_clock;
    SettingsState _state;
    BrokerSettings _settings;
    std::uint32_t _revision;
    std::uint32_t _retryRequests;
    std::uint32_t _writes;
    bool _savedSinceStart;
    std::uint32_t _lastSaveMs;
};

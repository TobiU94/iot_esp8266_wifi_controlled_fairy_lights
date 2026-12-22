#include "BrokerSettingsService.h"

#include <cstdio>
#include <cstring>

#include "BrokerSettingsCodec.h"

namespace
{
    const char *const CHANGED_USER = "You changed the user: enter the password for the new user";
}

BrokerSettingsService::BrokerSettingsService(ISettingsStorage &storage, const IClock &clock)
    : _storage(storage), _clock(clock), _state(SettingsState::Empty), _settings{}, _revision(0),
      _retryRequests(0), _writes(0), _savedSinceStart(false), _lastSaveMs(0)
{
}

void BrokerSettingsService::load()
{
    BrokerSettingsCodec::Record record;
    BrokerSettings loaded;
    SettingsState state = SettingsState::Invalid;
    if (_storage.read(record, sizeof(record)))
    {
        state = BrokerSettingsCodec::decode(record, loaded);
    }
    // Only a different result is a change: re-reading the same invalid
    // record keeps the revision (data-model.md "Revision").
    if (state != _state || !sameSettings(loaded, _settings))
    {
        ++_revision;
    }
    _state = state;
    _settings = loaded;
}

SubmitResult BrokerSettingsService::submit(const SettingsForm &form)
{
    // 1. Validate and merge (data-model.md "Validation", "Merging"). Nothing
    //    rejected here counts toward the save limits.
    if (const char *message = validateForm(form))
    {
        return SubmitResult{SubmitOutcome::Invalid, message};
    }
    BrokerSettings merged;
    std::strcpy(merged.address, form.address);
    parsePort(form.port, merged.port);
    std::strcpy(merged.user, form.user);
    if (form.password[0] != '\0')
    {
        std::strcpy(merged.password, form.password);
    }
    else if (form.user[0] != '\0' && _settings.password[0] != '\0')
    {
        // An empty password field keeps the stored password only for the
        // same user; it is never sent under another user's name (FR-020b).
        if (std::strcmp(form.user, _settings.user) != 0)
        {
            return SubmitResult{SubmitOutcome::Invalid, CHANGED_USER};
        }
        std::strcpy(merged.password, _settings.password);
    }
    const SettingsState mergedState = merged.address[0] == '\0' ? SettingsState::Empty : SettingsState::Valid;

    // 2. Save limits (data-model.md "Save limits", FR-020f): at most one
    //    write or retry request every 10 s, at most 20 writes per boot.
    const std::uint32_t now = _clock.millis();
    const bool tooSoon = _savedSinceStart && static_cast<std::uint32_t>(now - _lastSaveMs) < MIN_SAVE_INTERVAL_MS;
    if (mergedState == _state && sameSettings(merged, _settings))
    {
        if (tooSoon)
        {
            return SubmitResult{SubmitOutcome::TooSoon, nullptr};
        }
        ++_retryRequests;
        _savedSinceStart = true;
        _lastSaveMs = now;
        return SubmitResult{SubmitOutcome::Unchanged, nullptr};
    }
    if (tooSoon)
    {
        return SubmitResult{SubmitOutcome::TooSoon, nullptr};
    }
    if (_writes >= MAX_WRITES_PER_BOOT)
    {
        return SubmitResult{SubmitOutcome::LimitReached, nullptr};
    }

    // 3. Write. A failed write still erased flash, so it counts.
    BrokerSettingsCodec::Record record;
    BrokerSettingsCodec::encode(merged, record);
    const bool written = _storage.write(record, sizeof(record));
    ++_writes;
    _savedSinceStart = true;
    _lastSaveMs = now;
    if (!written)
    {
        return SubmitResult{SubmitOutcome::StorageFailed, nullptr};
    }
    _settings = merged;
    _state = mergedState;
    ++_revision;
    return SubmitResult{SubmitOutcome::Saved, nullptr};
}

SettingsState BrokerSettingsService::state() const
{
    return _state;
}

const BrokerSettings &BrokerSettingsService::settings() const
{
    return _settings;
}

std::uint32_t BrokerSettingsService::revision() const
{
    return _revision;
}

std::uint32_t BrokerSettingsService::retryRequests() const
{
    return _retryRequests;
}

SettingsView BrokerSettingsService::view() const
{
    SettingsView view;
    std::strcpy(view.address, _settings.address);
    std::snprintf(view.port, sizeof(view.port), "%u", static_cast<unsigned>(_settings.port));
    std::strcpy(view.user, _settings.user);
    view.passwordStored = _settings.password[0] != '\0';
    return view;
}

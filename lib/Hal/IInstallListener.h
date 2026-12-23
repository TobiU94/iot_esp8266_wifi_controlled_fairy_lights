#pragma once

// Told right before the updater installs firmware, so a part that talks to
// the outside can say goodbye first: the Home Assistant link publishes
// "offline" (specs/003-home-assistant-integration FR-016a, research R11).
// The install blocks the lamp right after this returns, and a successful one
// restarts it. Plain C++, no Arduino headers. In lib/Hal with the other
// shared contracts, so the link doesn't depend on the updater's library.
class IInstallListener
{
public:
    virtual ~IInstallListener() = default;

    // Called once per install attempt, before the installer. Returns quickly.
    virtual void installStarting() = 0;
};

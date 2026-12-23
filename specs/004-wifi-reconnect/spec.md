# Feature Specification: Lamp Finds Its Way Back onto Wi-Fi

**Feature Branch**: `feature/004-wifi-reconnect`

**Created**: 2026-12-15

**Status**: Released in v0.6.0 (PRs #70–#75, release PR #76; 2026-12-21)

**Input**: User description: "picking up the topic we noted down as G1 in feature_backlog/repo_constitution_analysis: \"After a power cut the lamp must find its way back onto Wi-Fi on its own, even if the router comes up later; define what happens when the connection is lost and how long the setup portal stays open.\""

**Background**: finding **G1** (HIGH, constitution Principle II) of the owner's constitution
analysis `feature_backlog/repo_constitution_analysis_2026-12-12.md` (untracked). Also settles
the open constitution follow-up "relay state after ... loss of connectivity" (Principle II)
for the Wi-Fi boundary. Builds on release `v0.5.0` (spec 002: first update check right after
the network is up, retries after a failed check).

## Overview

A bottle lamp has no buttons and no display. Everything it does, switching the lights and
installing updates, needs its home Wi-Fi. Today:

- At power-on the lamp tries the saved Wi-Fi network once. If that fails, it opens its
  **setup network** (`FairyLight-Setup`) and waits there **forever**: it never tries the
  saved network again.
- After a **power cut**, the lamp usually starts faster than the router. It finds no
  network, opens the setup network, and stays there. When the router is back, the lamp
  doesn't notice. Someone has to unplug it and plug it in again.
- The lamp has a "restart after a failed setup" path, but it can never run, because the
  setup network never closes.
- What happens when the connection drops **while the lamp is running** (router restart,
  Wi-Fi off at night) is not specified anywhere. Neither is the state of the lights while
  the lamp waits for Wi-Fi.

This feature makes the lamp return to its saved Wi-Fi network on its own, however late the
router comes back, bounds how long the setup network stays open, and defines the lamp's
behavior, including the lights, while it has no connection.

### Owner decisions (2026-12-15)

| # | Question | Decision |
|---|----------|----------|
| Q1 | How long the setup network stays open when a saved network exists but can't be reached at power-on | **5 minutes, once after each power-on**; then the lamp only retries the saved network. |
| Q2 | Setup network when the connection is lost while the lamp runs | **Never.** To reconfigure, unplug the lamp and plug it in again (Q1 window). |
| Q3 | Restart as a last resort after a long time offline | **Only when the lights are off**, after 1 hour offline. |

Reason: the open setup network stays short and predictable, and the lights never change
because of Wi-Fi.

## Clarifications

### Session 2026-12-15

- Q: If a device stays connected to the open setup network without anyone entering anything, how long should that keep the setup network open? → A: Not at all. A connected device has no effect: the setup network closes 5 minutes after it opened, and closes at once when the saved network is joined, connected device or not. An owner who is too slow power-cycles the lamp again. Reason: a device that remembers `FairyLight-Setup` and joins it automatically must not keep the lamp off its home network.
- Q: When the lamp was powered on but its router never came back, from when is the 1 hour before a self-restart counted? → A: From power-on (or from the self-restart that started this boot). The first self-restart comes 1 hour after power-on, never while the setup network is open. After the first join, the hour counts from the moment of each loss.

### Session 2026-12-15 (consistency analysis)

- Q: How many on-device trials prove the success criteria? → A: One run per case, with the real times. The rules themselves (timers, phases, counting) are proven by the native tests with a simulated clock; the lamp runs confirm the hardware, router and WiFiManager behave.
- Q: Does a device on the setup network suspend the 2-minute rejoin promise? → A: Yes, bounded: while a device is connected to the setup network, the lamp doesn't disturb it with join attempts; it then rejoins within 2 minutes after the setup network closed (which is at most 5 minutes after it opened). FR-003 states the exception.
- Q: How does the work reach `develop`? → A: PR 1 is the branch `feature/004-wifi-reconnect` and carries these spec documents with the groundwork; later PRs use `feature/004-wifi-reconnect-<part>` branches (core, adapters, restart, status).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - After a power cut the lamp comes back on its own (Priority: P1)

Power returns after an outage. The lamp starts within seconds; the router needs a few
minutes (some need ten or more). The lamp keeps trying its saved network and joins it as
soon as the router is ready. Shortly afterwards it can be switched again from the app or
home automation, and it checks for updates as usual. Nobody has to touch it.

**Why this priority**: This is G1 itself: a common field failure that today needs a
person to unplug the lamp. With several lamps in a home, every power cut means a round of
re-plugging.

**Independent Test**: With a lamp that has a saved network, switch the router off, power
the lamp on, wait 15 minutes, switch the router on. Without touching the lamp, confirm that
it answers on the home network within the time in SC-001.

**Acceptance Scenarios**:

1. **Given** a lamp with a saved network and the router reachable, **When** the lamp is
   powered on, **Then** it joins the network as today, without opening the setup network.
2. **Given** a lamp with a saved network and the router off, **When** the lamp is powered on
   and the router comes back 2 minutes later, **Then** the lamp joins the saved network
   without any action, within 2 minutes after the router's network is available.
3. **Given** the same, **When** the router comes back only after 2 hours, **Then** the
   lamp still joins on its own, within 2 minutes after the network is available.
4. **Given** the lamp joined after waiting, **When** it is on the network, **Then** it
   answers under its usual network name and address, accepts light commands, and makes its
   first update check right away (as specified in 002).
5. **Given** a lamp with a saved network is powered on and the router stays off, **When**
   1 hour has passed since power-on, **Then** the lamp restarts itself (lights off,
   FR-012), opens no setup network after that restart, and keeps trying the saved network.

---

### User Story 2 - The setup network is available when needed, but not forever (Priority: P1)

The owner sets up a new lamp, or has replaced the router or changed the Wi-Fi password.
The lamp then can't join the saved network, and the owner needs the setup network to
enter the new details. At the same time, a lamp that is only waiting for a slow router
must not stay stuck in setup, and must not offer an open setup network around the clock.

**Why this priority**: It is the other half of G1: the setup network must not block the
return to the saved network (User Story 1), but the owner must still be able to reach it
to reconfigure a lamp, without a USB cable.

**Independent Test**: (a) Erase the saved network: the setup network appears and stays
until the lamp is configured. (b) With a saved network and the router off: the setup
network appears, and closes after the bounded time in FR-006, also with a phone still connected to it (FR-008). (c) With a wrong saved
password: power-cycle the lamp, join the setup network within the bounded time, enter the
right password: the lamp joins the home network.

**Acceptance Scenarios**:

1. **Given** a lamp with no saved network (new or erased), **When** it is powered on,
   **Then** it opens the setup network and keeps it open until a network has been entered
   and joined.
2. **Given** a lamp with a saved network that it can't join at power-on, **When** the
   first connection attempt fails, **Then** the setup network opens, and the lamp keeps
   trying the saved network while it is open.
3. **Given** the setup network is open and nobody uses it, **When** the saved network
   becomes reachable, **Then** the lamp closes the setup network and joins the saved one.
4. **Given** the setup network is open and nobody uses it, **When** 5 minutes have passed
   (FR-006), **Then** the setup network closes, does not open again until the next
   power-on, and the lamp keeps trying the saved network (FR-007).
5. **Given** the owner is connected to the setup network, **When** they enter a new network
   and the lamp can join it, **Then** the lamp saves it, closes the setup network and joins
   the new one; from then on it uses the new network after every power-on.
6. **Given** the owner enters a wrong password in the setup network, **When** the lamp can't
   join, **Then** the setup network stays available (or opens again) so the owner can
   correct it, and the previously saved network is not lost unless the new one worked.

---

### User Story 3 - A dropped connection during operation heals itself (Priority: P1)

The lamp is running and the connection drops: the router restarts for an update, the
Wi-Fi is switched off at night, or the signal fades. The lights stay as they were. When
the network is back, the lamp rejoins it by itself and can be switched again.

**Why this priority**: Router restarts happen regularly (firmware updates, provider
resets, night schedules). A lamp that needs a power cycle afterwards is as bad as G1.
Leaving the lights as they are avoids lamps going dark, or lighting up, just because the
router restarted.

**Independent Test**: With the lamp running and the lights on, switch the router off for
10 minutes, then on. Confirm the lights never changed and that the lamp answers again
within the time in SC-002, without being touched.

**Acceptance Scenarios**:

1. **Given** the lamp is on the network with the lights on, **When** the connection is lost,
   **Then** the lights stay on; with the lights off, they stay off.
2. **Given** the connection was lost, **When** the network is available again after any
   length of absence, **Then** the lamp rejoins on its own within 2 minutes and answers
   under its usual network name.
3. **Given** the lamp rejoined, **When** a light command arrives, **Then** it is carried out
   as usual.
4. **Given** the connection is lost, **When** an automatic update check falls due, **Then**
   it fails as "could not reach the update server" and is retried as specified in 002; no
   update is installed while the lamp is offline.
5. **Given** the connection is lost while the lamp is running, **When** it stays lost,
   **Then** the lamp never opens the setup network (FR-011).
6. **Given** the connection was lost with the lights off, **When** it has stayed lost for
   1 hour, **Then** the lamp restarts itself and keeps trying the saved network after the
   restart (FR-012).
7. **Given** the connection was lost with the lights on, **When** it stays lost for any
   length of time, **Then** the lamp never restarts itself and the lights stay on (FR-012).

---

### User Story 4 - The owner can see that the connection had problems (Priority: P3)

The owner notices a lamp didn't react for a while last night. Once the lamp is reachable,
its status tells how long it has been connected, how often the connection was lost since
the lamp started, and how long the last outage lasted. The owner can tell a Wi-Fi problem
from a lamp problem without a serial cable.

**Why this priority**: The constitution asks lamps to fail visibly (Principle II), but a
lamp can only report its Wi-Fi trouble after the trouble is over. It is useful for
diagnosis, but the lamp works without it, so it is P3.

**Independent Test**: Start a lamp, cut the router for 5 minutes twice, then query the
status: it reports 2 losses, the last one about 5 minutes long, and connected for the time
since the last return.

**Acceptance Scenarios**:

1. **Given** the lamp started and joined without losing the connection, **When** the owner
   queries the status, **Then** it reports zero losses and the time since it joined.
2. **Given** the connection was lost twice since start, **When** the owner queries the
   status, **Then** it reports 2 losses, the duration of the last one, and the time since
   the lamp rejoined.
3. **Given** the lamp waited for Wi-Fi at power-on, **When** the owner queries the status,
   **Then** it reports how long it took from start until it first joined the network.

---

### Edge Cases

- **Router back, internet not yet**: the lamp joins the Wi-Fi (normal for this boundary);
  update checks fail as "could not reach" and are retried per 002. Light commands from the
  home network work.
- **Wrong saved password or replaced router**: the lamp can't tell this apart from a router
  that is off (see Failure states). It keeps trying, which never succeeds; the owner
  reconfigures it through the setup network (User Story 2).
- **Saved network comes back while a device is connected to the setup network**: the lamp
  doesn't actively try to join while the device is connected (FR-003 exception), so it
  joins within 2 minutes after the setup network closed (which is 5 minutes after it
  opened). When it joins, it closes the setup network; anything not yet submitted is lost. Details already
  submitted are tried first (FR-009); if they work, they replace the saved network.
- **Wrong details on a lamp that was never set up**: a failed entry leaves the lamp "not set
  up": nothing is saved, and the setup network stays open without limit, also after the
  next power-on (FR-005, FR-009).
- **A device stays on the setup network** (a phone that joined it automatically, or an owner
  who is slow): it doesn't keep the setup network open; it closes after 5 minutes (FR-008).
- **Brief drop (a few seconds)**: handled like any loss: the lights stay unchanged, and the
  lamp counts it as a loss in its status (User Story 4).
- **Address changes after rejoining** (the router hands out a different address): the lamp
  is still found under its network name.
- **Repeated power cuts in a row** (power flickers several times): every start behaves like
  the first one; nothing accumulates, nothing is lost from the saved network.
- **Setup network and update**: before the first join of a boot no update check runs; after
  a loss, a check that falls due fails at once and nothing is installed (FR-014).
- **Lights while waiting at power-on**: the lights are off from the moment of power-on until
  a command switches them on (FR-010), including the whole time the lamp waits for Wi-Fi or
  has its setup network open. Today they are undefined until the lamp has joined.
- **Several lamps**: all lamps open a setup network with the same name. That is finding G2
  and out of scope here; this spec must not make it worse (for example by keeping setup
  networks open longer than needed).

## Requirements *(mandatory)*

### Functional Requirements

**Joining at power-on**

- **FR-001**: At power-on, a lamp with a saved network MUST try to join it before doing
  anything else with the network.
- **FR-002**: A lamp MUST keep trying its saved network, with no limit on the total waiting
  time, until it joins it or the owner enters a different network. A failed attempt MUST
  NOT make the lamp give up on the saved network.
- **FR-003**: Once the saved network is reachable again, the lamp MUST join it within
  2 minutes, however long it had been unreachable. Exception: while a device is connected
  to the setup network, the lamp MAY hold back its join attempts so as not to disturb that
  device; it MUST then join within 2 minutes after the setup network closed (at most
  5 minutes after it opened, FR-006, FR-008).
- **FR-004**: After joining (at power-on or later), the lamp MUST provide all its usual
  services: light commands, its network name, status, and update checks (first check as
  specified in 002).

**Setup network**

- **FR-005**: A lamp with no saved network MUST open the setup network at power-on and keep
  it open until a network has been entered and joined.
- **FR-006**: A lamp with a saved network that it can't join at power-on MUST open the
  setup network once, for 5 minutes, starting when the first attempt to join has failed.
  While it is open, the lamp MUST keep trying the saved network (FR-002).
- **FR-007**: When the 5 minutes run out without the setup network being used, the lamp MUST
  close it and keep trying the saved network. The setup network MUST NOT open again until
  the next power-on or restart (except a self-restart, FR-012). An owner who entered a
  network that can't be joined gets the setup network back for a new 5-minute window
  (FR-009).
- **FR-008**: A device connected to the setup network MUST NOT keep it open: the setup
  network closes when its 5 minutes are over or when the saved network is joined, whether a
  device is connected or not. Only details the owner has already submitted are tried
  before it closes (FR-009).
- **FR-009**: A network entered through the setup network MUST replace the saved one only
  after the lamp has joined it. If it can't be joined, the previously saved network MUST
  stay saved and the setup network MUST be available again so the owner can correct the
  entry. If no network was saved before, the failed details MUST NOT stay saved: the lamp
  remains "not set up" (FR-005).

**Lights and behavior without a connection**

- **FR-010**: The lights MUST be off from power-on until a command switches them on. This
  includes the time the lamp waits for Wi-Fi or has its setup network open.
- **FR-011**: When the connection to the home network is lost while the lamp runs, the
  lights MUST keep their last commanded state, and the lamp MUST keep trying to rejoin
  (FR-002, FR-003). It MUST NOT open the setup network during such a loss, however long it
  lasts; reconfiguring is done by power-cycling the lamp (FR-006).
- **FR-012**: When the lamp has been without its home network for 1 hour without
  interruption and the lights are off, it MUST restart itself, as a last resort against a
  stuck connection. The hour counts from power-on (or from the self-restart that started
  this boot) while the lamp hasn't joined yet, and from the moment of the loss after it has
  joined; every join starts the count anew. The lamp never restarts itself while the setup
  network is open. If it is still offline 1 hour after a self-restart, it restarts again. With the
  lights on it MUST NOT restart itself, however long the loss lasts. Because the lights can't
  be switched while offline, a loss that started with the lights on never leads to a
  self-restart. After a self-restart the lamp MUST NOT open the setup network; it only
  keeps trying the saved network (keeps the Q1 decision of one window per power-on). The
  serial log MUST state the reason for a self-restart.
- **FR-013**: While waiting for Wi-Fi, the lamp MUST stay responsive in itself: waiting MUST
  NOT stop it from serving the setup network, rejoining, or (once joined) answering
  requests. Waiting MUST NOT block the lamp's other work (constitution Principle VIII).
  Exception: after the owner submits a network in the setup network, the lamp tries it and
  doesn't serve the setup pages for up to 22 seconds; this bound MUST be documented and
  measured on the lamp.
- **FR-014**: While the lamp is not joined to its home network, no update MUST be installed.
  An update check that falls due then fails at once as "could not reach the update server"
  and is retried as specified in 002.

**Visibility**

- **FR-015**: The lamp MUST log, on its serial output, every change of its Wi-Fi state: joined
  (with network name and address), lost, rejoined (with the outage length), setup network
  opened and closed (with the reason: time-out, saved network back, new network entered).
  When the setup network closes because the lamp joined, the close is logged first, then
  the join. The log MUST NOT contain the Wi-Fi password.
- **FR-016**: The lamp's status MUST report, for the time since start: how long the lamp
  took to first join the network, how long it has now been joined, how many times the
  connection was lost, and how long the last loss lasted. None of this is kept across a
  restart.
- **FR-017**: Querying the status MUST NOT change any reported value.

### Lights and Wi-Fi state

| Situation | Lights | Network services |
|-----------|--------|------------------|
| Power-on, before joining (waiting or setup network open) | Off (FR-010) | Setup network only, if open; no light commands, no update checks |
| Joined | As commanded | All (FR-004) |
| Connection lost while running | Unchanged (FR-011) | None until rejoined; checks fail and are retried (FR-014); no setup network |
| Offline for 1 hour with lights off | Off (unchanged) | Self-restart (FR-012), then saved network only, no setup network |
| Restart for any other reason (power, update) | Off until commanded (FR-010) | As at power-on, including the 5-minute setup window if needed |

The lamp has no buttons. Without a network connection the lights can't be switched at
all; this is a known limitation, not a failure.

### Failure states (constitution Principle II)

| Boundary | Normal | Degraded | Unavailable | Invalid |
|----------|--------|----------|-------------|---------|
| Home Wi-Fi network | Joined; all services work. | Joined, but no internet: light commands work, update checks fail and are retried (002). Weak signal with short drops: each drop is handled as a loss (FR-011) and counted (FR-016). | Router off, out of range, or saved details wrong: lamp keeps trying (FR-002); setup network 5 minutes after power-on only (FR-005 to FR-007); lights per FR-010/FR-011; self-restart per FR-012. | Not detectable as such: a wrong password or a changed network looks like "unavailable" (see below). |
| Setup network | Owner enters details; lamp joins and saves them. | n/a | Not opened, or closed after 5 minutes (FR-006/FR-007): reachable again by power-cycling the lamp. | Entered details can't be joined: old network kept, setup network available again (FR-009). |
| Lights (commanded relay state) | As commanded. | n/a | No commands possible while offline; the state is kept (FR-011). | n/a (no feedback: the reported state is the commanded state, not a measured one). |
| Self-restart marker (lamp memory that survives a restart but not a power cut) | Present after a self-restart: no setup network (FR-012). | n/a | Absent (power-on, update restart, any other reset): normal start, setup window if needed. | Garbled or present after a reset that wasn't a self-restart: treated as absent, so a normal start. Worst case: the setup network opens once for 5 minutes. |
| Status reply `/wifi/status` | Connection record as JSON. | n/a | Lamp offline: no reply (nothing on the home network can reach it). | Reply can't be built (too long): error 500; no state changes. |

The lamp can't reliably tell a router that is off from a wrong saved password or a
replaced router. It treats all of them as "unavailable" and keeps trying. Consequence: after
a router or password change, the lamp stays offline until the owner reconfigures it through
the setup network, which is reachable by power-cycling the lamp (FR-006).

### Network exposure (constitution Principle IV)

- The setup network is **open** (no password), as today. Anyone in radio range who joins it
  while it is open can enter a different network for the lamp and so take control of its
  lights. This spec does not add a password; it reduces the exposure by limiting the setup
  network, when a saved network exists, to 5 minutes per power-on (FR-006, FR-007, FR-011). This MUST be documented as
  a known limitation.
- The Wi-Fi password MUST NOT appear in logs (FR-015), in the status (FR-016), or in any
  HTTP response.
- The status information added by FR-016 contains no secrets and changes no state; it is as
  reachable as the existing status (unauthenticated, home network only).
- No new state-changing endpoint is added.

### Field update safety (constitution Principle III)

This feature changes Wi-Fi provisioning and startup. A lamp that fails to rejoin its network
can't receive the fix over the air. Therefore:

- The release that brings this feature MUST be checked on a lamp for a full update cycle
  (join, check, install the next release) before it reaches `main`.
- The on-device checks MUST include: router off at power-on and on later; router restart
  while running; 1 hour offline with the lights off and with them on; no saved network;
  wrong saved password and recovery through the setup network.

### Constitution alignment

| Principle | How this spec complies |
|---|---|
| I. Platform abstraction | Rules are stated without hardware; the plan keeps them in core logic behind contracts. |
| II. Explicit failure behavior | "Failure states" covers every boundary this feature touches: Wi-Fi, setup network, lights, self-restart marker, status reply. Lights on loss and at power-on are defined (FR-010, FR-011). |
| III. Recoverable field updates | "Field update safety": full update cycle on a lamp before `main`; rejoin without limit (FR-002). |
| IV. Network exposure | "Network exposure": the open setup network is a known limitation, now limited; one read-only endpoint; no password anywhere. |
| V. Incremental change | Delivered as five small PRs (plan); existing update behavior (002) unchanged. |
| VI. Tests and quality gates | All decision rules are testable with a simulated clock. Adapter behavior (restoring or erasing details, FR-009; lights at power-on, FR-010; the 22 s pause, FR-013; the log output, FR-015) is checked on the lamp, as the success criteria and quickstart say. |
| VII. Labeled evidence | Success criteria name on-device runs; native tests and builds are reported separately. |
| VIII. Timing discipline | Waiting never blocks (FR-013); the one bounded exception (22 s after a submit) is stated. |
| IX. Simplicity | No new product features beyond G1: no password for the setup network, no unique names (G2). |

### Key Entities

- **Saved network**: the home Wi-Fi name and password stored on the lamp. Survives restarts
  and power cuts. Replaced only by a network that the lamp has joined (FR-009).
- **Setup network**: the lamp's own open Wi-Fi network for entering a home network. Has an
  open/closed state, a reason for closing, and a bounded open time when a saved network
  exists.
- **Connection record** (since start, not kept across restarts): time until first joined,
  time of the last join, number of losses, duration of the last loss.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: After a power cut, a lamp whose router comes back after 2 minutes, 15 minutes
  or 2 hours answers on the home network within 2 minutes after the router's network is
  available, without anyone touching the lamp (one on-device run per case, release times).
- **SC-002**: After a router restart while the lamp runs with the lights on (outages of 10
  minutes and 2 hours), the lamp answers again within 2 minutes after the network is back,
  and its lights never changed during the outage (one run per case).
- **SC-003**: With a saved network that can't be reached, the setup network is open for at
  most 5 minutes after each power-on without someone using it, and never during a loss
  while running or after a self-restart (checked in the 2-hour run of SC-001).
- **SC-004**: An owner who replaced the router can bring a lamp onto the new network in under
  5 minutes, without a USB cable: power-cycle, join the setup network within its 5-minute window, enter the details.
- **SC-005**: A newly set-up lamp, or one with an erased network, offers its setup network
  continuously until configured.
- **SC-006**: After a night with two router outages, the lamp's status reports both losses
  and the length of the last one, within 10 seconds of accuracy.
- **SC-007**: A lamp offline with the lights off restarts itself 1 hour after it went
  offline (checked in the 2-hour run of SC-001); one that lost its connection with the
  lights on never restarts and its lights stay on (the 2-hour run of SC-002).
- **SC-008**: No release with this feature reaches `main` without a recorded on-device
  check of a full update cycle and of the scenarios in "Field update safety".

## Assumptions

- **Relay state at power-on**: "off until commanded" (FR-010) matches today's behavior once the
  lamp has joined, and the reasoning of spec 002 (updates are usually installed before
  anyone switches the lights on). This spec makes it hold from the first moment of
  power-on as well. Restoring the lights after a power cut is out of scope.
- **Reconfiguration path**: the owner can always power-cycle the lamp (it is plugged in) to get
  the setup network back. There is no reset button.
- **2-minute rejoin bound**: a router's network typically needs a few seconds to join once it
  is up; 2 minutes leaves room for a periodic retry and the router's own start-up of its
  address service.
- **Network name**: the lamp keeps its current network name; unique names per lamp are G2,
  a separate spec.
- **Setup network name and openness** stay as today (`FairyLight-Setup`, no password).
  Adding a password is a possible follow-up.
- **Where status appears**: FR-016 says what is reported, not under which address; the plan
  decides whether it extends an existing status reply or adds one.
- **Home automation (spec 003, draft)**: reconnecting to a message broker after a Wi-Fi loss
  belongs to that spec; this spec only guarantees the Wi-Fi connection comes back.
- **Out of scope**: G2 (unique names), a password for the setup network, restoring the light
  state after a power cut, roaming between several access points, and changing how update
  checks are scheduled (002 stays as it is).

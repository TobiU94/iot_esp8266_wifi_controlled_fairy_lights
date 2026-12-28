# Feature Specification: Control the Lamps from Home Assistant

**Feature Branch**: `feature/003-home-assistant-integration`

**Created**: 2026-12-13

**Status**: Released in v0.7.0 (PRs #84–#89, release PR #90; 2026-12-23)

**Input**: User description: "so, I want to conveniently be able to control the lights from my Home Assistant app, too. In a previous session, another agent suggested that MQTT would be the method of choice to achieve this. Is that true? Or are there better options? Please take a look at HOME_ASSISTANT_MQTT_INTEGRATION.md and help specifying the feature please."

**Background**: the owner's planning note `HOME_ASSISTANT_MQTT_INTEGRATION.md` (untracked,
2026-12-11). This spec takes over its goals and topic sketch as input and sharpens two
points (see "Refinements to the planning note"). The owner deleted the note on 2026-12-23,
after the release: this spec and the README section "Home Assistant" supersede it.

## Overview

Today each bottle lamp is switched through its own web address (`/on`, `/off`). The owner
uses Home Assistant (HA) for the rest of the home and wants the lamps there too: in the HA
app, in dashboards, in automations and by voice, like any other light.

### Approach decision: message broker with HA's automatic discovery

The options, compared against what the owner asked for (convenient, in the HA app) and
against the constitution:

| Option | What HA gets | Firmware change | Verdict |
|---|---|---|---|
| **Message broker (MQTT) with HA discovery** | A lamp device that appears by itself, state pushed instantly, "unavailable" when the lamp is off the network; no HA configuration files | New broker link, broker settings stored on the lamp | **Chosen.** HA's standard path for self-built devices that don't run ESPHome. |
| HA "RESTful switch" polling the lamp's web API | A switch configured by hand in HA's configuration files; state polled (default every 30 s); "unavailable" when a poll fails | Small: one read-only state address | Good fallback with no broker and no secrets on the lamp, but not "appears by itself" and state lags. Not chosen. |
| HA `rest_command` + template switch, or `command_line` switch | Switch whose state HA only assumes, or polls via a shell command | None or small | Rejected: weakest of the HTTP variants. |
| HomeKit accessory (paired via HA's HomeKit Controller) | Device appears by itself, pushed state, no broker | Large; pairing cryptography takes seconds and much of the ESP8266's memory | Rejected: conflicts with the non-blocking loop and memory limits (Principle VIII). |
| Matter | | Not supported on the ESP8266 | Rejected. |
| Rewrite in ESPHome | Native HA integration | Total rewrite | Rejected: discards the custom OTA path, web API, HAL and tests. |

So the earlier suggestion holds: MQTT is the right choice here, **provided the owner runs a
broker** (the Mosquitto add-on on a Home Assistant OS/Supervised install; see Assumptions).
If no broker can be run, the RESTful-switch fallback above is the alternative, which would
need a separate, smaller spec.

### Refinements to the planning note

The planning note fits the constitution; this spec sharpens two points:

- **Reported state.** The note's "real relay state" contrasts the lamp *reporting* its state
  with HA merely *assuming* it, and that contrast is kept (Story 2). Because the relay gives
  no feedback, the reported state is the **commanded** state (Principle II), so the
  documentation calls it that. This changes wording only, not what HA shows.
- **Broker outages.** The note already requires a non-blocking reconnect with backoff and no
  reconnect during an update. This spec adds a time limit for a single connection attempt
  (FR-014), defined failure states with status reporting (Principle II), and an on-device
  update cycle with the HA link active (SC-009, Principle III).

## Clarifications

### Session 2026-12-13

- Q: How does the owner change the broker settings after setup: only by running the setup
  portal again, by re-opening it on demand (button, double power cycle, web address), or on
  a settings page in the lamp's web interface? → A: Settings page in the lamp's web
  interface (unauthenticated). Reason: most convenient, Wi-Fi stays untouched, and the added
  exposure is small compared to the existing unauthenticated `/on` and `/off`; documented
  as a known limitation (FR-020, Network exposure).
- Q: What else should HA show beyond the on/off control and device information: nothing,
  read-only diagnostics (update available, last update check, Wi-Fi signal), or those plus
  an update control? → A: Nothing else in this spec (FR-023). Read-only diagnostics come as
  a small follow-up spec after this one; an update control only if still wanted after that.
  Reason: keeps this spec small. Recorded in `feature_backlog/home_assistant_diagnostics.md`.
- Q: Should the broker settings be entered only on the new settings page, or also in the
  `FairyLight-Setup` page shown on first Wi-Fi setup? → A: Settings page only; the setup
  page stays unchanged (FR-019). Reason: lamps already in use never show the setup page
  again, one entry point means less code and testing, and Wi-Fi setup (a recovery-critical
  path, Principle III) stays untouched.
- Q: How should the owner tell several lamps apart in Home Assistant? → A: Default name with
  a short hardware suffix (e.g. "Fairy Lights 3F2A1C"), also shown on the lamp's help page
  (`/`); the owner renames lamps in HA (FR-003). Reason: unique without extra settings; HA
  keeps the owner's name across restarts and updates.

### Session 2026-12-21

- Q: While the lamp runs an update check or installs firmware (both block the lamp's work
  loop: a version lookup 3–6 s normally, 15 s for a silent server, up to about 100 s; an
  install 25–31 s, accepted in spec 002 / PR #64), which time limits still apply? → A: The
  time limits apply only while no update check or install runs. During one, commands wait
  until it ends and the last one wins; the link survives a lookup of up to 15 s; longer
  blocks may show the lamp unavailable in HA (known limitation); the 60 s limit after a
  power cut stays (FR-013, FR-013a). Reason: testable limits, honest about the accepted
  blocking, no non-blocking update check (finding C5) pulled into this spec.
- Q: Should switching and answer times be measured on the lamp (from arrival of a request or
  command until it switches, answers or reports) rather than end to end from the phone or
  HA? → A: On the lamp, checked against timestamps in its serial log; end-to-end times are
  recorded but are not pass/fail, and Wi-Fi delays are a known limitation (FR-013b).
  Reason: the home Wi-Fi already delays 1–2 % of web requests by 1–3 s (spec 002, finding
  SC-007), independent of the firmware.
- Q: Should each lamp appear in HA as a light or as a switch? → A: As a light, on/off only (no
  brightness, no color) (FR-001). Reason: it is a lamp, so HA's light lists, "all lights off"
  actions and voice commands about lights should include it; changing the type later would
  give it a new entity in HA and break automations.
- Q: Which HA link events should the lamp write to its serial log? → A: Each change of link
  state (connecting, connected, failing with reason, off) with the uptime in ms, and each
  settings change (address and user, never the password); failed retries within the same
  state are not logged, the status shows their count (FR-021a). Reason: like the Wi-Fi log of
  spec 004; gives on-device checks their timestamps without flooding the log during outages.
- Q: When the owner clears the broker address, should the lamp remove itself from HA or stay
  there as unavailable? → A: Stay as unavailable; the owner deletes the device in HA by hand
  if it's no longer wanted (FR-020d). Reason: name, room and automations survive switching
  the link off and on again.

### Session 2026-12-21 (after analysis of plan and tasks)

- Q: The settings page is unauthenticated and every save rewrites flash, which wears out
  after a limited number of writes; how should saves be limited? → A: No write when nothing
  changed (an unchanged save only makes the lamp reconnect at once), at most one save every
  10 seconds, at most 20 saves per power-on (FR-020f). Reason: a script or a web page could
  otherwise wear the flash out in about a day, a fault no update can repair.
- Q: A broker that accepts the connection but never answers makes one connection attempt
  block for up to 1.6 s (the MQTT library waits for its answer in whole seconds); accept or
  change the library? → A: Accept, as a documented known limitation (FR-013, FR-014).
  Reason: rare (mainly while the broker starts), short, no lasting effect; the library is
  well understood.
- Q: During an install HA could keep showing the lamp available for up to about 45 s, while
  commands sent then are lost; reword, or have the lamp say "offline" first? → A: The lamp
  publishes "offline" right before an install starts, and reconnects if the install fails
  (FR-016a). Reason: HA shows the true situation at once.
- Q: The owner changes the broker user but leaves the password field empty; keep the stored
  password, or refuse? → A: Refuse with a message; a changed user needs its password
  (FR-020b). Reason: catches the mistake on the page, never sends one account's password
  with another account's name.
- Q: Which limits apply to the settings fields? → A: Address and user at most 63
  characters, password at most 127; names ending in `.local` are refused with a message
  (the lamp can't resolve them); clearing the address keeps port, user and password
  (FR-019, FR-020c).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Switch a lamp from the Home Assistant app (Priority: P1)

The owner has entered the broker details on the lamp once. From then on, the lamp shows up
in HA as a device with an on/off control, without any editing of HA configuration. The
owner switches it on and off from the HA app, from dashboards, from automations and by
voice assistant, and the light follows within about a second.

**Why this priority**: this is the feature. Everything else supports it.

**Independent Test**: on a lamp with broker settings entered and an HA instance using the
same broker: the lamp appears in HA, and toggling it in HA switches the relay.

**Acceptance Scenarios**:

1. **Given** a lamp with valid broker settings and HA connected to the same broker, **When**
   the lamp starts, **Then** HA lists a new device for this lamp with one on/off control,
   without any change to HA's configuration files.
2. **Given** the lamp shown in HA and the lights off, **When** the owner switches it on in
   HA, **Then** the relay switches on within 1 second (FR-013b) and HA shows it on.
3. **Given** the lights on, **When** the owner switches it off in HA, **Then** the relay
   switches off within 1 second (FR-013b) and HA shows it off.
4. **Given** two or more lamps on the same broker, **When** they start, **Then** each
   appears in HA as its own device with its own control and a distinct default name whose
   suffix matches the one on that lamp's help page, and switching one leaves the others
   unchanged.
5. **Given** the owner renamed the lamp or put it in a room in HA, **When** the lamp
   restarts or updates its firmware, **Then** the name, room and automations in HA stay
   intact (the lamp keeps the same identity).

---

### User Story 2 - HA always shows what the lamp was last told (Priority: P1)

The owner still switches lamps through the existing web addresses sometimes (bookmarks,
scripts). HA shows the lamp's current commanded state no matter which way it was switched,
and the state is never stale after a restart of the lamp, of HA or of the broker.

**Why this priority**: a control that shows the wrong state makes automations misfire
("turn off if on") and makes the owner distrust HA.

**Independent Test**: switch via the web address and watch HA; restart HA and check the
state it shows.

**Acceptance Scenarios**:

1. **Given** the lamp shown off in HA, **When** someone switches it on via `/on`, **Then**
   the lamp reports it on within 2 seconds (FR-013b) and HA shows it on.
2. **Given** the lamp on, **When** HA restarts, **Then** after HA is back, it shows the lamp
   on without the lamp restarting and without the owner doing anything.
3. **Given** the lamp on, **When** the lamp restarts (power cut, update), **Then** the lamp
   comes back with the lights off (unchanged behavior, FR-012) and HA shows it off.
4. **Given** any state shown in HA, **Then** the documentation and the device information in
   HA describe it as the state the lamp last commanded, not a measured state.

---

### User Story 3 - See in HA when a lamp can't be reached (Priority: P2)

When a lamp loses power or network, HA shows it as unavailable instead of keeping the last
state, so the owner and automations know commands won't arrive. When it comes back, it
becomes available again on its own.

**Why this priority**: bottle lamps are often switched off at a wall switch or timer; HA
must not show "on" for a lamp without power.

**Independent Test**: cut the lamp's power and watch HA; restore it and watch again.

**Acceptance Scenarios**:

1. **Given** the lamp available in HA, **When** its power is cut, **Then** HA shows it
   unavailable within 60 seconds.
2. **Given** the lamp unavailable, **When** power returns and the network is up, **Then** HA
   shows it available with its current state within 60 seconds after the lamp's network
   connection is up.
3. **Given** the lamp powered but the broker stopped, **When** the broker comes back,
   **Then** the lamp reconnects on its own and HA shows it available with the correct state
   within 60 seconds, without a lamp restart.
4. **Given** the lamp available in HA, **When** it starts installing a firmware update,
   **Then** HA shows it unavailable at once, and after the restart available again with the
   lights off (FR-016a, FR-012).

---

### User Story 4 - The lamp keeps working without HA (Priority: P1)

A broker outage, wrong broker settings or an HA restart must not break the lamp: the web
addresses keep switching it, and its automatic firmware updates keep working. A lamp
without broker settings behaves exactly as today.

**Why this priority**: every release is installed unattended on lamps in the field
(Principle III). A broker problem that stalled the lamp, or its update path, could leave
lamps that only a USB cable can fix.

**Independent Test**: with the broker stopped or the password wrong, switch the lamp via the
web addresses and let it run an update check; then repeat with no broker settings at all.

**Acceptance Scenarios**:

1. **Given** broker settings entered but the broker unreachable, **When** someone calls
   `/on` or `/off` while no update check or install runs (FR-013a), **Then** the lamp
   answers and switches within 1 second (FR-013b), every time.
2. **Given** the broker unreachable for longer than the update interval, **Then** update
   checks happen on schedule and a newer release is installed as usual.
3. **Given** no broker settings, **Then** the lamp makes no broker connection attempts and
   all existing web addresses behave as before this feature.
4. **Given** wrong broker credentials, **Then** the lamp keeps retrying at a slow rate,
   reports in its status that the broker refused the login, and stays switchable via the
   web addresses.

---

### User Story 5 - Set up and check the broker link (Priority: P2)

The owner enters the broker address, port, user and password on the lamp's settings page,
without building firmware and without putting the password into the repository. Wi-Fi is set
up exactly as today; the broker comes second. The owner can look up on
the lamp whether the HA link is working and, if not, why.

**Why this priority**: required for Story 1, but kept separate because how settings are
entered and changed is a security and usability decision of its own.

**Independent Test**: enter settings on the settings page of a lamp with Wi-Fi set up; check the lamp's status for
the link state; enter a wrong password and check that the status says so.

**Acceptance Scenarios**:

1. **Given** a lamp connected to Wi-Fi with no broker settings, **When** the owner enters
   broker settings on the settings page and saves, **Then** the lamp stores them, connects
   within 60 seconds, and uses them after every restart and update.
2. **Given** a lamp set up through `FairyLight-Setup`, **Then** the setup page looks and
   behaves as before this feature, and the HA link stays off until broker settings are
   entered (Story 4, scenario 3).
3. **Given** a running lamp with broker settings stored, **When** the owner opens the
   lamp's settings page in a browser, changes the broker address and saves, **Then** the
   lamp keeps its Wi-Fi connection, stores the new settings and connects to the new broker
   within 60 seconds, without a restart.
4. **Given** the settings page, **When** it is opened, **Then** it shows the stored address,
   port and user, but never the password; **When** the owner saves with the password
   field left empty, **Then** the stored password is kept.
5. **Given** the settings page, **When** the owner saves an invalid value (empty user with
   a password, port outside 1–65535, a `.local` address, a changed user without its
   password, a field over its length limit), **Then** the lamp rejects it with a message,
   keeps the previous settings, and the HA link continues unchanged.
6. **Given** the settings page, **When** the owner clears the broker address and saves,
   **Then** the lamp disconnects, HA shows it unavailable (the device stays in HA), and it
   stops all connection attempts. **When** the owner enters broker settings again, **Then**
   the lamp re-appears as the same device, with its name, room and automations in HA.
7. **Given** any link state, **When** the owner reads the lamp's status, **Then** it shows
   whether the HA link is off (not configured), connecting, connected, or failing, and for
   a failure the reason (broker unreachable, login refused, settings invalid), how long ago
   the last successful connection was, and never the password.

---

### Edge Cases

- **HA and web switch at the same moment**: the last command the lamp receives wins; HA ends
  up showing that state.
- **Command arrives while the lamp is offline**: HA can't deliver it; when the lamp comes
  back it does **not** apply commands sent while it was away. It reports its own state and
  HA shows that.
- **Unknown or malformed command** (anything other than on/off): ignored, the relay stays
  as is, the lamp reports its current state again so HA doesn't show a pending change, and
  the event is logged.
- **Repeated "on" while on**: no visible change; state reported as on.
- **Broker restarts and forgets everything** (no persistence): the lamp's device and state
  re-appear in HA within 60 seconds after the lamp reconnects.
- **HA restarts but the broker keeps running**: HA re-learns device and state (Story 2,
  scenario 2).
- **Broker address that doesn't resolve, wrong port, port 0 or above 65535, empty user with
  a password**: settings treated as invalid or the broker as unreachable, reported in the
  status, web control unaffected.
- **Stored broker settings unreadable or corrupt** (e.g. after a power cut while saving):
  the lamp treats them as invalid, makes no connection attempts, reports "failing, settings
  invalid" in its status, and the owner re-enters them on the settings page. Wi-Fi and web control are
  unaffected.
- **Saving the settings fails** (the flash write doesn't complete): the page says so, the
  previous settings stay in use, and the HA link continues unchanged.
- **Many saves in a row** (a script, or a web page submitting the form in the background):
  at most one save every 10 seconds and 20 per power-on are written (FR-020f); further
  saves are refused with a message until the time has passed or the lamp is restarted.
- **Wi-Fi drops**: the relay keeps its state (spec 004 FR-011); the link reconnects after
  Wi-Fi returns. The broker link starts only after the lamp's first join of a boot, like
  the web server and update checks (spec 004).
- **Firmware update in progress**: right before the install starts, the lamp tells HA it
  is unavailable (FR-016a). Commands sent during the install and restart are lost. After the
  restart it re-appears with the lights off (FR-012). If the install fails, the lamp keeps
  running its previous firmware and re-appears within the limits of FR-011. No reconnect
  attempt delays or interrupts an install.
- **Command from HA during an update check**: the lamp acts on it when the check ends
  (FR-013a); if several arrive, the last one wins. A check of up to 15 s keeps the lamp
  available in HA; a longer one may show it unavailable until the check ends, then it
  re-appears with its state (FR-004).
- **Several lamps, one broker**: identities never collide (FR-002).
- **Lamp moved to another HA / broker**: new settings, same lamp identity; the old HA keeps
  a stale device that the owner deletes by hand.

## Requirements *(mandatory)*

### Functional Requirements

**Discovery and identity**

- **FR-001**: With valid broker settings, the lamp MUST announce itself to HA through HA's
  standard automatic discovery, so that HA creates a device with one on/off control without
  changes to HA configuration files. The control MUST be a light that supports on/off only
  (no brightness, no color), so it appears among HA's lights and in actions and voice
  commands for lights.
- **FR-002**: Each lamp MUST have a stable identity derived from its hardware, unchanged by
  restarts, firmware updates and new broker or Wi-Fi settings, and unique among lamps.
- **FR-003**: The device information shown in HA MUST include a default name made of
  "Fairy Lights" and a short suffix taken from the lamp's identity (FR-002), unique among the
  owner's lamps; the owner can rename it in HA. The same suffix MUST be shown on the lamp's
  help page (`/`), so the owner can match a lamp in HA to a lamp's web address. The device
  information MUST also include the installed firmware version and a link to the lamp's web
  interface.
  After a firmware update the version shown MUST be the new one.
- **FR-004**: The lamp MUST re-announce itself and its state whenever it (re)connects to the
  broker and whenever HA announces that it has (re)started.

**Control and state**

- **FR-005**: An "on" command from HA MUST switch the relay on, an "off" command off, each
  within 1 second of arrival at the lamp.
- **FR-006**: After any switch, whatever its source (HA, web address, startup), the lamp MUST
  report the new commanded state to HA within 2 seconds when the link is up.
- **FR-007**: The reported state MUST be the commanded state. Documentation and HA-facing
  descriptions MUST NOT present it as measured (Principle II).
- **FR-008**: Commands other than "on" and "off" MUST be ignored without changing the relay,
  MUST be logged, and MUST cause the lamp to report its current state again.
- **FR-009**: The lamp MUST NOT act on commands that were sent while it was disconnected.
- **FR-010**: Existing web addresses (`/on`, `/off`, `/ota/*`, `/wifi/status`, `/build/info`,
  `/`) MUST keep their current behavior. The only change: the help page (`/`) additionally
  shows the lamp's suffix (FR-003) and lists the new settings page and HA link status address.

**Availability**

- **FR-011**: HA MUST show the lamp as unavailable within 60 seconds after the lamp loses
  power or network, and available again within 60 seconds after its link is back.
- **FR-012**: After power-up, reset or a restart after a firmware update, the relay MUST start
  off, and when Wi-Fi is lost it MUST keep its current state (spec 004 FR-010 and FR-011; this
  spec doesn't change them). When the broker link is lost, the relay MUST also keep its
  current state.

**Robustness (Principles II, III, VIII)**

- **FR-013**: While the broker is unreachable, refuses the login, or the settings are invalid,
  the lamp MUST keep answering web requests within 1 second and MUST keep its update checks
  and installs working. Exception: while a broker accepts the connection but doesn't answer,
  an answer MAY take up to 1.6 seconds, at most once per connection attempt (FR-014); this
  MUST be documented as a known limitation.
- **FR-013a**: The time limits of this spec for switching, reporting and answering (FR-005,
  FR-006, FR-013, FR-020d) apply while no update check or install runs. An update check or
  install blocks the lamp (spec 002: a version lookup takes 3–6 s normally, 15 s for a silent
  server, up to about 100 s; an install 25–31 s); during it:
  - commands from HA and web requests wait until it ends; then the lamp acts on them in
    order of arrival, so the last one wins;
  - the broker link MUST survive a block of up to 15 s without HA showing the lamp
    unavailable;
  - a longer block MAY show the lamp unavailable in HA; afterwards it MUST re-appear with
    its state within the limits of FR-011. This MUST be documented as a known limitation;
  - the limit of FR-011 after the lamp loses power or network stays 60 seconds.
- **FR-013b**: The time limits for switching, reporting and answering (FR-005, FR-006,
  FR-013) count on the lamp, from the arrival of a command or web request until the relay
  switches, the answer is sent or the state report is sent. The lamp's serial log MUST record,
  with its uptime in milliseconds, each command and web request that switches the relay, the
  switch, and the state report, so the limits can be checked. Delays between the lamp and the
  phone, browser or HA (home Wi-Fi, broker, HA) are outside these limits; they are recorded
  in on-device checks and MUST be documented as a known limitation.
- **FR-014**: No single connection attempt MAY hold up the lamp's other work for longer than
  a documented bound, which the plan MUST set and justify: at most 0.3 seconds when the
  broker's host is off, and at most 1.6 seconds when a broker accepts the connection but
  doesn't answer.
- **FR-015**: After a failed connection, the lamp MUST retry on its own:
  - broker unreachable: first retry after 5 seconds, then doubling, capped at 30 seconds, so
    the lamp is back in HA within 60 seconds after the broker returns (Story 3);
  - login refused or settings invalid: every 5 minutes, since waiting won't fix it;
  - saving new settings (FR-020d) starts an attempt right away, regardless of the wait.
- **FR-016**: The lamp MUST NOT attempt a broker connection while a firmware install is in
  progress, and the HA link MUST NOT delay the start of an install.
- **FR-016a**: Right before a firmware install starts (automatic or requested), the lamp
  MUST tell HA it is unavailable and close the broker link. If the install fails and the lamp
  keeps running, it MUST reconnect at once and re-appear in HA.
- **FR-017**: Without broker settings, the lamp MUST make no broker connection attempts.
- **FR-018**: The new firmware MUST still fit the OTA flash budget (Principle III); the plan
  MUST report the size and memory growth.

**Settings and status**

- **FR-019**: The owner MUST be able to enter broker address (IP address or host name, at
  most 63 characters), port (default 1883), user (at most 63 characters) and password (at
  most 127 characters) on the lamp's settings page (FR-020), stored on the lamp and kept
  across restarts and firmware updates. Empty address means "HA link off"; clearing it keeps
  the stored port, user and password. The Wi-Fi setup page (`FairyLight-Setup`) MUST stay
  unchanged.
- **FR-020**: The owner MUST be able to view and change the broker settings at any time on
  a settings page of the lamp's web interface, without re-entering Wi-Fi and without a
  restart:
  - **FR-020a**: Viewing the page MUST NOT change anything; changes MUST be accepted only as
    a form submission (not by opening an address), so link previews and browser prefetch
    can't change settings.
  - **FR-020b**: The page MUST NOT reveal the stored password; an empty password field on
    save MUST keep the stored password, unless the user was changed while a password is
    stored: then the save MUST be refused with a message asking for the new user's password.
    With no stored password, a user with an empty password field is saved without a
    password. An empty user means no login
    and drops the stored password.
  - **FR-020c**: Invalid input MUST be rejected with a message, keeping the previous
    settings unchanged (Principle II, invalid state). Invalid includes: a field over its
    limit (FR-019), a port outside 1–65535, a password with an empty user, and an address
    ending in `.local` (the lamp can't resolve such names; the message asks for the IP
    address).
  - **FR-020d**: Valid new settings MUST be stored and used for a new connection within
    60 seconds; an empty broker address switches the HA link off (FR-017). Switching it off
    MUST leave the device in HA, shown unavailable, and MUST NOT remove its announcement;
    removing an unwanted device is done by hand in HA.
  - **FR-020e**: Saving MUST NOT block the lamp beyond the bound of FR-014.
  - **FR-020f**: To protect the flash from wear, saving MUST NOT write when nothing changed
    (such a save MUST start a connection attempt at once instead; it counts toward the
    10-second limit but not toward the 20), MUST write at most once every 10 seconds, and at
    most 20 times per power-on. A refused save MUST say why and keep
    the previous settings.
- **FR-021**: A read-only status address of the lamp, listed in its help text (`/`), MUST
  report the link state (off, connecting, connected,
  failing), for failures the reason (unreachable, login refused, settings invalid), the
  number of failed attempts in a row, and how long ago the link was last up.
- **FR-021a**: The lamp's serial log MUST record, with its uptime in milliseconds, each change
  of the link state (connecting, connected, failing with its reason, off) and each change of
  the broker settings (address, port and user; never the password, FR-022). A failed retry
  that doesn't change the state or reason MUST NOT add a log line; the status (FR-021)
  counts it.
- **FR-022**: The broker password MUST NOT be compiled into firmware, committed, written to
  logs, published to the broker, or included in any web response (Principle IV).

**Scope of what HA sees**

- **FR-023**: HA MUST show only the on/off control and the device information of FR-003.
  The lamp MUST NOT publish further diagnostics or accept commands other than on/off over
  the broker. Diagnostics and an update control in HA are a follow-up (backlog note
  `feature_backlog/home_assistant_diagnostics.md`).

### Failure states (constitution Principle II)

| State | Example | Lamp's reaction | Seen in HA | Seen on the lamp |
|---|---|---|---|---|
| Normal | Connected | Commands and state flow | Available, correct state | Status: connected |
| Not configured | No broker address | No attempts; web-only as today | No device | Status: off |
| Degraded | Wi-Fi up, broker down or not reachable | Retries with backoff; web control and updates unaffected | Unavailable | Status: failing, unreachable, count, last-up age |
| Degraded | Update check running (lamp blocked, FR-013a) | Commands wait until it ends, last wins | Available for blocks up to 15 s; may show unavailable for longer ones | — (the update status of spec 002 shows the check) |
| Unavailable | Firmware install running (FR-016a) | `offline` published and link closed right before; commands sent during the install are lost; reconnects after a failed install | Unavailable at once | — (serial log of the install) |
| Unavailable | Lamp powered off or Wi-Fi down | Nothing to do (relay keeps state while powered) | Unavailable within 60 s | — |
| Invalid | Login refused, settings invalid, unknown command | Login/settings: slow retry, reported. Command: ignored, state re-reported, logged | Unavailable / unchanged state | Status: failing with reason; log entry |

Settings storage (the lamp's flash):

| State | Example | Lamp's reaction | Seen on the lamp |
|---|---|---|---|
| Normal | Settings read and saved | Used for the link | Settings page shows them |
| Degraded | Save refused by the wear limits (FR-020f) | Nothing written; previous settings kept | Page says why |
| Unavailable | The flash write doesn't complete | Previous settings kept; link unchanged | Page: "Could not save; previous settings kept" |
| Invalid | Stored record unreadable or corrupt (power cut while saving) | Link off as `settingsInvalid`, re-read every 5 minutes | Status: failing, settings invalid |

Not detectable by the lamp: whether HA itself is running (only the broker is visible), and
whether the light actually lights (no relay feedback). Consequence: HA may show "on" for a
lamp whose bulb or relay has failed; this is documented, not hidden.

### Network exposure (constitution Principle IV)

| What | Exposes | Changes state | Who can reach it |
|---|---|---|---|
| Lamp's announcement and state messages on the broker | Lamp identity, firmware version, IP-based web link, on/off state, availability | No | Anyone with broker read access |
| Lamp's command channel on the broker | — | Yes: switches the relay | Anyone with broker write access; the broker requires a login |
| Lamp status entry for the HA link | Link state, reason, counters, broker address; **never** the password | No | Anyone on the home network (unauthenticated, like all lamp web addresses) |
| Lamp settings page for the broker | Broker address, port, user; **never** the password | Yes: replaces the broker settings, can switch the HA link off | Anyone on the home network (unauthenticated) |

Authentication: the command channel is protected by the broker's login. The settings page is
**not** authenticated (owner decision 2026-12-13). Reason: anyone on the home network can
already switch the lamp via `/on` and `/off`; through the settings page they can at most cut
the lamp off from HA or point it at a broker of their own, and they can't read the stored
password. A web page the owner visits on any device in the home network could also submit
the form in the background, with the same consequences; because each save writes flash, the
wear limits of FR-020f keep this from damaging the lamp. This MUST be documented as a known
limitation; the signed-request idea in the backlog
(`endpoint_authentication_signed_requests.md`) would close it later. The connection
between lamp and broker is unencrypted on the home network, so the broker password and
commands can be read by someone who can capture that traffic; this MUST be documented as a
known limitation (encryption costs memory and time the ESP8266 can't spare). The existing
web addresses stay unauthenticated, as already documented in the backlog note
`endpoint_authentication_signed_requests.md`; this feature doesn't weaken them.

### Key Entities

- **Lamp identity**: stable unique ID from the hardware; its short suffix; default display
  name "Fairy Lights <suffix>".
- **Broker settings**: address, port, user, password; stored on the lamp; "off" when the
  address is empty. Password is a secret (FR-022).
- **HA link state**: off / connecting / connected / failing, failure reason, consecutive
  failures, time since last connected. Exists only since the last restart.
- **Commanded light state**: on / off, as last commanded; source of truth for both web and HA.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: After entering broker settings, the lamp appears in HA within 1 minute, with no
  HA configuration file edited.
- **SC-002**: In 20 of 20 switches from the HA app, made while no update check or install
  runs, the relay switches within 1 second of the command's arrival, as the lamp's serial log
  shows (FR-013b). The end-to-end time in HA is recorded.
- **SC-003**: In 20 of 20 switches via the lamp's web address, made while no update check or
  install runs, the lamp sends the new state to the broker within 2 seconds of the switch, as
  its serial log shows (FR-013b). The time until HA shows it is recorded.
- **SC-004**: After the lamp's power is cut, HA shows it unavailable within 60 seconds; after
  power returns, available with the right state within 60 seconds of the lamp's network
  connection.
- **SC-005**: With the broker stopped for one hour, every web switch during that hour made
  while no update check or install runs is answered within 1 second of its arrival, as the
  lamp's serial log shows (FR-013b), and the lamp completes an update check (and an install,
  when a newer release exists) during the outage.
- **SC-006**: A lamp without broker settings passes every existing test and on-device check
  unchanged.
- **SC-007**: The broker password appears in none of: repository, published firmware,
  serial log, web responses, broker messages.
- **SC-008**: After an HA restart, the lamp shows the correct state in HA within 1 minute
  without touching the lamp.
- **SC-009**: A full OTA update cycle on a lamp with the HA link active succeeds, and the lamp
  re-appears in HA with the new firmware version (on-device check, Principle III). The first
  release with the link can't be updated *from* a release that has it; it verifies the update
  path with the link active and the settings surviving an update, and SC-009 is completed with
  the next release that contains the link.

## Assumptions

- The owner runs HA with a reachable MQTT broker (Mosquitto add-on, or a broker elsewhere on
  the home network) and the HA MQTT integration, and has a broker login for the lamps
  (planning note, "HA side"). If not, the RESTful-switch fallback applies (Overview).
- Lamps and broker are on the same trusted home network; no access from outside the home.
- One control per lamp: the relay is on/off only (no brightness, no color).
- Default broker port 1883, unencrypted (see Network exposure).
- The lamp's own status reports cover the time since the last restart, like the update
  check status of spec 002.
- Diagnostics in HA (update available, last update check, Wi-Fi signal) and an update control
  in HA are **out of scope** (FR-023); see `feature_backlog/home_assistant_diagnostics.md`.
- Restoring the previous light state after a restart is **out of scope** (FR-012); it stays
  a separate follow-up, as decided in spec 002.
- The lamps' shared network name (`esp8266.local`) collides when several lamps run; this
  spec doesn't fix it, because HA uses the broker identity, not the network name.
- Implementation notes in the planning note (library choice, topic names, buffer size, and
  modelling the broker link as an explicit state machine) are input for `/speckit-plan`,
  not approved by this spec.

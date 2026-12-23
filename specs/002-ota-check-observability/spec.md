# Feature Specification: Reliable, Observable Update Checks

**Feature Branch**: `feature/002-ota-check-observability`

**Created**: 2026-12-13

**Status**: Released in v0.5.0 (PRs #64–#67, release PR #68; 2026-12-15)

**Input**: User description: "please pick up the broader, a little smarter setup of this whole thing we were thinking about in feature_backlog/ota_check_observability.md. Specify the feature in more detail. If you need my input to get it defined high-level ask."

**Background**: the owner's backlog note `feature_backlog/ota_check_observability.md`
(untracked; decision D3 of bug `ota-install-result-discarded`, the `TODO` item "lastCheck for new
firmware (timestamp)", and finding G4 of the constitution analysis). Builds on release
`v0.4.0`, which reports the last install attempt in the lamp's status (`lastInstall`).

## Overview

A bottle lamp looks for new firmware on its own and installs it without anyone present.
Today the owner can't tell whether that works:

- The first automatic check happens only after **24 hours without interruption**. A lamp
  on a wall switch or timer that is off every night **never checks and never updates**.
- A check that fails (no internet, update server down) leaves **no trace**, and the next
  attempt is a full day later.
- The status shows only the *current* state, fetched live, not what the last automatic check
  did or when.

This feature makes update checks **reliable** (a first check right after power-on, quicker
retries after a failure) and **observable** (outcome, age and, when known, the real time of
the last check and the last install attempt, plus when the next check is due).

### Owner decisions (2026-12-13)

| # | Question | Decision |
|---|----------|----------|
| Q1 | Scope | **A** last check and its age, **B** first check soon after power-on, **C** retry sooner after a failed check. **Not** D (lights back on after an update restart): own follow-up spec; this spec only documents the current behavior. |
| Q2 | How "when" is reported | **Both**: time elapsed since the event, always; the real date and time (UTC) once the lamp knows it. |
| Q3 | Survive a restart? | **No**: all reported information covers the time since the lamp last started. |

## Clarifications

### Session 2026-12-13

- Q: Should the lamp check for updates immediately once its network connection is up, retrying quickly (from 1 minute, doubling up to 24 hours) if the update server can't be reached? → A: Yes. First check immediately when the network connection is up, no start delay and no random spread; retries after 1, 2, 4, 8 … minutes, doubling, capped at the regular interval (24 h). Reason: after every start the relay is off, so a pending update is usually installed before anyone switches the lights on; a router that isn't ready yet only costs a few quick retries.
- Q: When a check finds a new release while the lights are on, should the lamp install it right away, or wait until the lights are switched off? → A: Wait. While the lights are on, an automatic check postpones the install; the lamp installs as soon as the lights are switched off, or at the next automatic check anyway (at most one interruption, at most about one regular interval of delay). Reason: permanently powered lamps then update right after being switched off, unnoticed, while every lamp still updates within about a day.

### Session 2026-12-13 (consistency analysis)

- Q: Which release does an install started by switching the lights off get: exactly the version the check found, or the newest published release? → A: The newest published release, through the same download link as today (FR-024). Reason: the download path stays unchanged; a per-version link would tie lamps to the tag naming. A withdrawn release costs at most one restart without a change.
- Q: How is "the time service doesn't slow the lamp down" measured? → A: Switching the lights on and off answers within 1 second with the time service unreachable, as with it reachable, and asking for the time never waits (SC-007). The status reply isn't used: its live lookup takes seconds anyway.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - See whether the last update check worked (Priority: P1)

The owner opens the lamp's status and sees how the last update check ended (could not
reach the update server, update information invalid, already up to date, or new version
found), how long ago it happened, the real time once known, and how many checks in a row
have failed to reach the update server. Without a serial cable and without waiting for the
next check, the owner knows whether the lamp's automatic updates are healthy.

**Why this priority**: This is the core gap. Without it, every other improvement (earlier
or more frequent checks) is invisible, and a lamp that silently stopped updating looks
exactly like a healthy one.

**Independent Test**: Make the update server unreachable for a lamp, trigger a check, then
query the status: it reports "could not reach the update server", a small elapsed time, and
one failed check in a row. Restore access, trigger a check: it reports "up to date" (or
"new version found") and zero failures in a row.

**Acceptance Scenarios**:

1. **Given** a lamp that started a few seconds ago and has not checked yet, **When** the
   owner queries the status, **Then** it reports that no check happened since start, with
   no elapsed time and no real time.
2. **Given** the update server was unreachable at the last check 6 hours ago, **When** the
   owner queries the status now (server reachable again), **Then** it reports the failed
   check, about 6 hours ago, with the server's error reason, even though a live query now
   succeeds.
3. **Given** the last check found that the published version is not newer than the running
   one, **When** the owner queries the status, **Then** it reports "up to date" and the time
   of that check.
4. **Given** the published update information is malformed, **When** a check runs, **Then**
   the status reports "update information invalid", distinct from "could not reach".
5. **Given** a check found a newer version and the install failed, **When** the owner
   queries the status, **Then** the last check reports "new version found" and the last
   install attempt reports the failure and its reason, each with its own time.
6. **Given** the owner queries the status repeatedly, **When** comparing the replies,
   **Then** none of them changed the reported check outcome, the failure count or the time
   of the next check.
7. **Given** the lamp knows the real time, **When** the owner queries the status, **Then**
   the last check and the last install attempt each carry their real date and time in UTC,
   including events that happened before the time became known.

---

### User Story 2 - A lamp that is only on for short periods still updates (Priority: P1)

A lamp is powered on and off with the lights (wall switch, timer, power strip), for example
every evening for a few hours. As soon as its network connection is up after each
power-on, it checks for an update, and installs a newer release if there is one, usually
before anyone has switched the lights on.

**Why this priority**: Today such a lamp never reaches 24 hours of uptime, so it never
checks and never receives fixes, including security and update-path fixes. It also makes
User Story 1 useful for these lamps: otherwise their status would always say "no check
since start".

**Independent Test**: Power a lamp on, note when its network connection comes up, and
confirm through the status (or the serial log) that the first check happens right after
it, without any manual trigger.

**Acceptance Scenarios**:

1. **Given** a lamp is powered on and connects to the network, **When** the connection is
   up, **Then** the lamp starts its first automatic check within 10 seconds, without a
   deliberate delay.
2. **Given** the first check after power-on succeeded, **When** time passes without
   restart, **Then** the following automatic checks happen once per regular interval
   (24 hours), as before.
3. **Given** the lamp is on the network but the router's internet isn't up yet, **When** the
   first check can't reach the update server, **Then** the lamp retries after 1 minute,
   then 2, 4, 8 … minutes (User Story 3), so it succeeds within minutes of the internet
   coming up.
4. **Given** a lamp is powered on and a newer release is published, **When** the first
   check runs, **Then** the lamp installs it and restarts (see "Lights during an update
   restart").

---

### User Story 3 - A failed check is retried soon instead of the next day (Priority: P2)

When a check can't reach the update server, the lamp tries again after 1 minute, then after
2, 4, 8 … minutes, doubling each time, up to the regular 24-hour interval, until a check
reaches the server again. The status shows when the next automatic check is due.

**Why this priority**: Short outages (router restart, provider hiccup, server outage) are
common. Without this, one unlucky moment delays an update by a full day, and with daily
power cycles possibly by many days. It is P2 because User Stories 1 and 2 already make the
problem visible and give every powered-on lamp a fresh first check.

**Independent Test**: Block the update server for a lamp, let an automatic check fail, and
confirm the status announces the next check about 1 minute later and the one after that
about 2 minutes later; restore access and confirm
that check succeeds and the next one is announced at the regular interval.

**Acceptance Scenarios**:

1. **Given** an automatic check could not reach the update server, **When** the owner
   queries the status, **Then** the next automatic check is announced in 1 minute.
2. **Given** consecutive automatic checks keep failing to reach the server, **When** each
   fails, **Then** the waiting time doubles (1, 2, 4, 8 … minutes, then hours) and never
   exceeds the regular interval (24 hours).
3. **Given** a retry reaches the update server, **When** it completes (with any other
   outcome), **Then** the failure count resets to zero and the next check is due after the
   regular interval.
4. **Given** the update information is invalid, or an install attempt failed, **When** the
   check completes, **Then** the next check follows the regular interval (no faster
   retries: retrying sooner wouldn't change a published file or a failing image, and would
   repeat downloads).
5. **Given** the owner triggers a manual check during a retry period, **When** it completes,
   **Then** its outcome is reported like any other check, but the automatic schedule is not
   moved.

---

### User Story 4 - An update doesn't switch off lights that are on (Priority: P2)

A lamp stays powered for days; its lights are switched on and off through the lamp
(by hand or by a home automation). When an automatic check finds a new release while the
lights are on, the lamp doesn't install it yet. It installs as soon as the lights are
switched off, so the restart goes unnoticed. If the lights are still on at the next
automatic check, it installs then anyway, so no lamp stays behind for more than about a day.

**Why this priority**: A permanently powered lamp checks at the same time every day (one
regular interval after its last start), often in the evening when the lights are on.
Without this, an update would switch the lights off in the middle of use and leave them off
(see "Lights during an update restart"). It is P2 because the first check right after
power-on already covers lamps that are powered with the lights.

**Independent Test**: With the lights on, let an automatic check find a newer release:
the status reports the update as postponed and the lights stay on. Switch the lights off:
the lamp installs within seconds. Repeat with the lights left on: at the next automatic
check the lamp installs anyway.

**Acceptance Scenarios**:

1. **Given** the lights are on, **When** an automatic check finds a newer release, **Then**
   no install starts, the lights stay on, and the status reports that an update is waiting
   for the lights to be switched off, with its version.
2. **Given** an update is waiting, **When** the lights are switched off, **Then** the lamp
   starts the install within 10 seconds.
3. **Given** an update is waiting and the lights stay on, **When** the next automatic check
   finds the release (or a newer one) still available, **Then** the lamp installs it even
   though the lights are on.
4. **Given** the lights are off (for example right after power-on), **When** an automatic
   check finds a newer release, **Then** the lamp installs it at once.
5. **Given** the owner triggers a manual check, **When** it finds a newer release, **Then**
   the lamp installs it at once, whether the lights are on or not (the owner asked for it).
6. **Given** an update is waiting, **When** the lamp loses power, **Then** the waiting
   update is forgotten (Q3); the first check after the next power-on finds it again, with
   the relay still off, and installs it.

---

### Edge Cases

- **Network connection not up at power-on** (router still starting): the first check waits
  for the connection and runs as soon as it is up. If the connection is up but the
  internet isn't, the first check fails and the quick retries (User Story 3) take over.
- **Several lamps come back together after a power cut**: they check at about the same
  time. Accepted: a household has only a few lamps.
- **Lamp switched off again before its first check completes** (or before a failed first
  check is retried successfully): no successful check in that run; the next power-on tries
  again. Accepted (see Assumptions).
- **Update found, install fails**: the check reports "new version found", the install
  attempt reports the failure; the next check follows the regular interval.
- **Successful install**: the lamp restarts on the new firmware and everything reported
  starts again from "no check since start" (Q3). The new version shows the success.
- **Real time becomes known after a check**: the real time of earlier events in the same
  run is filled in from the elapsed time.
- **Real time never becomes known** (no internet, time service unreachable): the real time
  stays empty; everything else works unchanged. The lamp keeps trying to obtain the time
  without disturbing light control or the web interface.
- **Implausible time received** (for example a date before the lamp's firmware was built):
  treated as "real time not known".
- **Very long uptime**: elapsed times stay correct beyond the lamp's internal counter range,
  because there is never more than 24 hours between automatic checks.
- **Status query while the update server is unreachable**: the reply still contains the
  last check, the last install attempt and the next check (as introduced in `v0.4.0` for the
  install attempt).
- **Lights switched off and on again within seconds while an update is waiting**: the
  install starts after the switch-off; a switch-on during the install is lost when the lamp
  restarts. Accepted.
- **A newer release appears while an update is waiting**: the next automatic check finds
  the newer one and installs it, even with the lights on (FR-023). If the lights are
  switched off before that check, the install gets the newer release too (FR-024).
- **The waiting release is withdrawn or the published information becomes invalid**: the
  next check clears the waiting update (FR-024). If the lights are switched off before
  that check, the install gets the newest remaining release; if that is the running
  version, the lamp only restarts once without a change. Accepted: releases are not
  withdrawn in normal operation.
- **Several manual checks in quick succession**: each is reported; the failure count counts
  every check that couldn't reach the server, manual or automatic.

## Requirements *(mandatory)*

### Functional Requirements

**Check outcome reporting (User Story 1)**

- **FR-001**: The lamp MUST record the outcome of every update check, automatic or manually
  triggered, as one of: *could not reach the update server*, *update information invalid*,
  *up to date*, *new version found*. Before the first check since start, the outcome MUST be
  *no check yet*.
- **FR-002**: For *could not reach the update server*, the lamp MUST record a short reason
  (for example the connection or server error), limited in length and restricted to plain
  printable characters, as already done for install errors.
- **FR-003**: The lamp MUST count consecutive checks that could not reach the update server,
  and reset the count to zero when a check reaches it.
- **FR-004**: The lamp's status report MUST include the last check's outcome, its reason (if
  any), the consecutive failure count, and when the check happened (FR-009).
- **FR-005**: Querying the status MUST NOT count as a check: it MUST NOT change the recorded
  outcome, the failure count or the schedule, even though it looks up the published version
  itself.
- **FR-006**: The status report MUST keep all fields that exist in `v0.4.0` with their
  meaning; the new information is added alongside. It MUST be included both when the live
  lookup succeeds and when it fails.

**Time of events (Q2)**

- **FR-007**: For the last check and the last install attempt, the status MUST report the
  time elapsed since the event in whole seconds, or "none" if there was no such event since
  start.
- **FR-008**: Once the lamp has obtained the real time from a network time service, the
  status MUST also report the real date and time (UTC) of these events, including events
  that happened before the time was obtained. While the real time is not known, this value
  MUST be reported as "not known", not as a guess.
- **FR-009**: Obtaining the real time MUST NOT delay start-up, light control or the web
  interface, and its failure MUST NOT affect update checks.
- **FR-010**: A received time that is implausible (earlier than the firmware's build date)
  MUST be treated as "real time not known".

**Check schedule (User Stories 2 and 3)**

- **FR-011**: After each start, the first automatic check MUST start as soon as the network
  connection is up (within 10 seconds), without a deliberate delay or random spread.
- **FR-012**: After an automatic check that reached the update server, the next automatic
  check MUST be due one regular interval (24 hours) later.
- **FR-013**: After an automatic check that could not reach the update server, the next
  automatic check MUST be due after 1 minute, doubling with each further consecutive
  failure (2, 4, 8 … minutes), and never later than the regular interval.
- **FR-014**: After *update information invalid* or a failed install attempt, the next
  automatic check MUST follow the regular interval.
- **FR-015**: Manually triggered checks MUST NOT change when the next automatic check is due.
- **FR-016**: The status MUST report when the next automatic check is due, as seconds from
  now.
- **FR-017**: The time between two automatic checks MUST never exceed the regular interval
  while the lamp is running.

**Unchanged behavior and limits**

- **FR-018**: What is installed and how (only a strictly newer, valid release; failure
  leaves the running firmware in place) MUST NOT change; only *when* an install starts
  changes (FR-021 to FR-025).
- **FR-019**: All reported information MUST cover the time since the last start only (Q3);
  nothing is kept across a restart or power cut.
- **FR-020**: A check, including the first one after start, MUST NOT block light control or
  the web interface for longer than a check does today.

**Updates while the lights are on (User Story 4)**

- **FR-021**: When an automatic check finds a newer release while the lights are on, the
  lamp MUST NOT start the install; it MUST record the update as waiting for the lights to be
  switched off. "Lights on" means the commanded relay state (the lamp has no feedback from
  the lights, constitution Principle II).
- **FR-022**: While an update is waiting, switching the lights off MUST start the install
  within 10 seconds.
- **FR-023**: If an update is still waiting at the next automatic check and that check finds
  a newer release, the lamp MUST install it even though the lights are on. The schedule
  after a postponing check follows the regular interval (FR-012).
- **FR-024**: The lamp MUST start an install only after a check has confirmed a valid,
  newer release. The install gets the newest published release at that moment, which is
  the confirmed release or a later one, the same way as today. A check that finds no newer
  release, or invalid update information, clears a waiting update.
- **FR-025**: A newer release found while the lights are off, and any newer release found by
  a manual check, MUST be installed at once (as today).
- **FR-026**: The status MUST report whether an update is waiting for the lights to be
  switched off, and its version.

### Lights during an update restart

The lights' state after an update restart is unchanged by this feature: **the relay is off
after every start, including the restart after an update.** This feature makes that
restart rarely noticeable:

- The first check runs right after the network connection comes up, so a pending update
  is usually installed while the relay is still off after power-on.
- An automatic check that finds an update while the lights are on waits until they are
  switched off (User Story 4).

The lights can still go off because of an update in three cases: at the fallback install
(FR-023), when a manual check finds an update while the lights are on (FR-025), and when
the lights are switched on during an install that has already started. Then they stay off
until switched on again. This is a **known limitation**; keeping the lights' state across an
update restart is a separate follow-up feature (owner decision Q1, option D).

### Failure states (constitution Principle II)

| Boundary | Normal | Degraded | Unavailable | Invalid |
|----------|--------|----------|-------------|---------|
| Update server (published version) | Check reports *up to date* or *new version found*; next check after the regular interval. | Network up, internet down: reported as *could not reach*, with reason; faster retries. | Same as degraded (the lamp can't tell the two apart). | *update information invalid*; never installed; regular interval. |
| Network time service | Real times reported. | Time obtained late: earlier events get their real time filled in. | Real time "not known"; checks and everything else unaffected; the lamp keeps trying. | Implausible time treated as "not known". |
| Lamp's internal clock | Elapsed times and schedule correct. | n/a | n/a | Counter wrap-around is handled; elapsed times stay correct (FR-017). |
| Firmware install | (unchanged from `v0.4.0`) failure reported with reason; running firmware kept. | n/a | n/a | n/a |
| Light state (commanded relay state) | Install waits while the lights are on, starts when they are switched off. | n/a | n/a | n/a (no feedback: the lamp can't tell whether the lights actually light; it uses the commanded state). |

The lamp can't detect whether the update server is unreachable because of the lamp's own
network, the router, the internet provider or the server; all are reported as *could not
reach*, with the low-level reason.

### Network exposure (constitution Principle IV)

- The status (already unauthenticated) additionally reveals: check outcomes and reasons,
  failure count, elapsed and real times, the next check time, and whether an update is
  waiting (with its version). No secrets. The README's
  list of unauthenticated data MUST include them.
- New outbound traffic: requests to a network time service. Nothing is sent but the
  standard time request; no new inbound endpoint is added.
- No new state-changing endpoint is added. Switching the lights off (an existing,
  unauthenticated command) can now also start a waiting install; it can't start an install
  that a check didn't find.

### Key Entities

- **Check record**: outcome of the last update check since start (*no check yet*, *could
  not reach*, *invalid*, *up to date*, *new version found*), its reason, the consecutive
  failure count, and when it happened (elapsed seconds; real time if known).
- **Install record** (exists since `v0.4.0`): outcome and reason of the last install
  attempt; gains the same "when" information as the check record.
- **Check schedule**: when the next automatic check is due; driven by the start time, the
  regular interval and the retry rule.
- **Waiting update**: a newer release found by an automatic check while the lights were on,
  with its version; cleared when installed, replaced by a newer find, or forgotten at a
  restart.
- **Time reference**: whether the real time is known since start and, if so, the relation
  between the lamp's internal clock and real time, used to derive real times of events.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A lamp that is powered on starts its first update check within 10 seconds
  after its network connection comes up, in 10 of 10 power-ons during on-device testing.
- **SC-002**: A lamp that is on for at least 10 minutes a day receives a newly published
  release on the first day it is on after publication.
- **SC-003**: From a single status query, the owner can tell for the last check: what
  happened, how long ago, the real time (once known), and how many checks in a row failed,
  without a serial cable.
- **SC-004**: After an outage of the update server (or of the router's internet) shorter
  than 1 hour, the lamp's next automatic check succeeds no later than 35 minutes after the
  outage ends.
- **SC-005**: While the lamp runs, the gap between two automatic checks never exceeds 24
  hours.
- **SC-006**: 20 consecutive status queries leave the reported check outcome, failure count
  and next-check time unchanged (apart from the elapsed times growing).
- **SC-007**: When the time service is unreachable, switching the lights on and off answers
  within 1 second, as with the time service reachable; asking for the real time never
  makes the lamp wait; and update checks still happen on schedule.
- **SC-008**: In on-device testing, a release found while the lights are on doesn't switch
  them off; it is installed within 10 seconds after they are switched off, or at the next
  automatic check if they stay on: no lamp misses a release for more than one regular
  interval plus its retries.

## Assumptions

- **Defaults chosen in the spec** (changeable via `/speckit-clarify`): retries after 1, 2,
  4, 8 … minutes, doubling, capped at the regular interval of 24 hours (first check right
  after the network connection: see Clarifications); reasons limited like install errors
  (at most 64 printable characters); real time in UTC, second precision; elapsed times in
  seconds.
- The regular interval stays 24 hours for release builds. Debug builds keep a configurable
  interval; for on-device testing, the start delay and retry times can be shortened in
  debug builds as well, so the behavior can be verified in under 30 minutes.
- *Faster retries* apply only when the update server can't be reached. Invalid update
  information and failed installs keep the regular interval.
- A manual check is reported like an automatic one and counts toward the failure count, but
  doesn't move the automatic schedule (as today), and installs a newer release at once,
  whatever the lights' state: it is an explicit request by the owner.
- Lamps that are switched off again within seconds of power-on, or before the router's
  internet is up, may not check successfully in that run; this is accepted.
- The network time service is a standard public one (or the home router, if it offers one);
  the choice is made in the plan. Lamps have no battery-backed clock.
- How the status is structured for the new information follows the existing layout of the
  status reply (nested objects next to the existing install record), so existing readers
  are unaffected.
- The number of lamps per household is small (a few); their first checks after a shared
  power cut may coincide, which the update server handles without any spreading.
- Out of scope: keeping lights on across an update restart (follow-up spec), a grace
  period before a waiting install after the lights are switched off, keeping
  information across restarts (Q3), signed firmware images (finding C3), authentication of
  the lamp's endpoints.

# Feature Specification: Reliable, Observable Update Checks

**Feature Branch**: `feature/002-ota-check-observability`

**Created**: 2026-12-13

**Status**: Draft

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

This feature makes update checks **reliable** (an early first check after power-on, quicker
retries after a failure) and **observable** (outcome, age and, when known, the real time of
the last check and the last install attempt, plus when the next check is due).

### Owner decisions (2026-12-13)

| # | Question | Decision |
|---|----------|----------|
| Q1 | Scope | **A** last check and its age, **B** first check soon after power-on, **C** retry sooner after a failed check. **Not** D (lights back on after an update restart): own follow-up spec; this spec only documents the current behavior. |
| Q2 | How "when" is reported | **Both**: time elapsed since the event, always; the real date and time (UTC) once the lamp knows it. |
| Q3 | Survive a restart? | **No**: all reported information covers the time since the lamp last started. |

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
every evening for a few hours. Shortly after each power-on, once its network connection
is up, it checks for an update, and installs a newer release if there is one.

**Why this priority**: Today such a lamp never reaches 24 hours of uptime, so it never
checks and never receives fixes, including security and update-path fixes. It also makes
User Story 1 useful for these lamps: otherwise their status would always say "no check
since start".

**Independent Test**: Power a lamp on, note when its network connection comes up, and
confirm through the status (or the serial log) that the first check happens within the
allowed window, without any manual trigger.

**Acceptance Scenarios**:

1. **Given** a lamp is powered on and connects to the network, **When** 5 minutes have
   passed since the connection came up, **Then** it has performed its first automatic
   check.
2. **Given** the first check after power-on succeeded, **When** time passes without
   restart, **Then** the following automatic checks happen once per regular interval
   (24 hours), as before.
3. **Given** several lamps lose power together and come back together, **When** they start,
   **Then** their first checks are spread over the start window rather than all at the same
   second.
4. **Given** a lamp is powered on and a newer release is published, **When** the first
   check runs, **Then** the lamp installs it and restarts (see "Lights during an update
   restart").

---

### User Story 3 - A failed check is retried soon instead of the next day (Priority: P2)

When a check can't reach the update server, the lamp tries again after 1 hour, then after 2,
4, 8 and 16 hours, and then at the regular 24-hour interval, until a check reaches the
server again. The status shows when the next automatic check is due.

**Why this priority**: Short outages (router restart, provider hiccup, server outage) are
common. Without this, one unlucky moment delays an update by a full day, and with daily
power cycles possibly by many days. It is P2 because User Stories 1 and 2 already make the
problem visible and give every powered-on lamp a fresh first check.

**Independent Test**: Block the update server for a lamp, let an automatic check fail, and
confirm the status announces the next check about 1 hour later; restore access and confirm
that check succeeds and the next one is announced at the regular interval.

**Acceptance Scenarios**:

1. **Given** an automatic check could not reach the update server, **When** the owner
   queries the status, **Then** the next automatic check is announced in 1 hour.
2. **Given** consecutive automatic checks keep failing to reach the server, **When** each
   fails, **Then** the waiting time doubles (1, 2, 4, 8, 16 hours) and never exceeds the
   regular interval (24 hours).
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

### Edge Cases

- **Network connection not up at power-on** (router still starting): the first check waits
  for the connection; the 5-minute window starts when the connection comes up. If the
  connection is up but the internet isn't, the first check fails and the retry schedule
  (User Story 3) takes over.
- **Lamp switched off again before its first check**: no check happens in that run; the
  next power-on starts a new window. Accepted (see Assumptions).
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

- **FR-011**: After each start, the first automatic check MUST happen within 5 minutes after
  the network connection comes up: after a fixed settling delay of 1 minute plus a random
  delay of up to 4 minutes, chosen anew at each start.
- **FR-012**: After an automatic check that reached the update server, the next automatic
  check MUST be due one regular interval (24 hours) later.
- **FR-013**: After an automatic check that could not reach the update server, the next
  automatic check MUST be due after 1 hour, doubling with each further consecutive failure
  (2, 4, 8, 16 hours), and never later than the regular interval.
- **FR-014**: After *update information invalid* or a failed install attempt, the next
  automatic check MUST follow the regular interval.
- **FR-015**: Manually triggered checks MUST NOT change when the next automatic check is due.
- **FR-016**: The status MUST report when the next automatic check is due, as seconds from
  now.
- **FR-017**: The time between two automatic checks MUST never exceed the regular interval
  while the lamp is running.

**Unchanged behavior and limits**

- **FR-018**: What is installed and how (only a strictly newer, valid release; failure
  leaves the running firmware in place) MUST NOT change.
- **FR-019**: All reported information MUST cover the time since the last start only (Q3);
  nothing is kept across a restart or power cut.
- **FR-020**: A check, including the first one after start, MUST NOT block light control or
  the web interface for longer than a check does today.

### Lights during an update restart

The lights' state after an update restart is unchanged by this feature: **the relay is off
after every start, including the restart after an update.** Because the first check now
happens a few minutes after power-on, an update will more often arrive while the lamp is in
use, so the lights may go off a few minutes after being switched on and stay off until
switched on again. This is a **known limitation**; keeping the lights' state across an
update restart is a separate follow-up feature (owner decision Q1, option D).

### Failure states (constitution Principle II)

| Boundary | Normal | Degraded | Unavailable | Invalid |
|----------|--------|----------|-------------|---------|
| Update server (published version) | Check reports *up to date* or *new version found*; next check after the regular interval. | Network up, internet down: reported as *could not reach*, with reason; faster retries. | Same as degraded (the lamp can't tell the two apart). | *update information invalid*; never installed; regular interval. |
| Network time service | Real times reported. | Time obtained late: earlier events get their real time filled in. | Real time "not known"; checks and everything else unaffected; the lamp keeps trying. | Implausible time treated as "not known". |
| Lamp's internal clock | Elapsed times and schedule correct. | n/a | n/a | Counter wrap-around is handled; elapsed times stay correct (FR-017). |
| Firmware install | (unchanged from `v0.4.0`) failure reported with reason; running firmware kept. | n/a | n/a | n/a |

The lamp can't detect whether the update server is unreachable because of the lamp's own
network, the router, the internet provider or the server; all are reported as *could not
reach*, with the low-level reason.

### Network exposure (constitution Principle IV)

- The status (already unauthenticated) additionally reveals: check outcomes and reasons,
  failure count, elapsed and real times, and the next check time. No secrets. The README's
  list of unauthenticated data MUST include them.
- New outbound traffic: requests to a network time service. Nothing is sent but the
  standard time request; no new inbound endpoint is added.
- No new state-changing endpoint is added.

### Key Entities

- **Check record**: outcome of the last update check since start (*no check yet*, *could
  not reach*, *invalid*, *up to date*, *new version found*), its reason, the consecutive
  failure count, and when it happened (elapsed seconds; real time if known).
- **Install record** (exists since `v0.4.0`): outcome and reason of the last install
  attempt; gains the same "when" information as the check record.
- **Check schedule**: when the next automatic check is due; driven by the start time, the
  regular interval and the retry rule.
- **Time reference**: whether the real time is known since start and, if so, the relation
  between the lamp's internal clock and real time, used to derive real times of events.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A lamp that is powered on performs its first update check within 5 minutes
  after its network connection comes up, in 10 of 10 power-ons during on-device testing.
- **SC-002**: A lamp that is on for at least 10 minutes a day receives a newly published
  release on the first day it is on after publication.
- **SC-003**: From a single status query, the owner can tell for the last check: what
  happened, how long ago, the real time (once known), and how many checks in a row failed,
  without a serial cable.
- **SC-004**: After an outage of the update server shorter than 1 hour, the lamp's next
  automatic check succeeds no later than 1 hour after the failed check.
- **SC-005**: While the lamp runs, the gap between two automatic checks never exceeds 24
  hours.
- **SC-006**: 20 consecutive status queries leave the reported check outcome, failure count
  and next-check time unchanged (apart from the elapsed times growing).
- **SC-007**: When the time service is unreachable, light control and the status respond as
  quickly as with the time service reachable, and update checks still happen on schedule.

## Assumptions

- **Defaults chosen in the spec** (changeable via `/speckit-clarify`): first check 1 minute
  plus up to 4 minutes random after the network connection; retries after 1, 2, 4, 8, 16
  hours, capped at the regular interval of 24 hours; reasons limited like install errors
  (at most 64 printable characters); real time in UTC, second precision; elapsed times in
  seconds.
- The regular interval stays 24 hours for release builds. Debug builds keep a configurable
  interval; for on-device testing, the start delay and retry times can be shortened in
  debug builds as well, so the behavior can be verified in under 30 minutes.
- *Faster retries* apply only when the update server can't be reached. Invalid update
  information and failed installs keep the regular interval.
- A manual check is reported like an automatic one and counts toward the failure count, but
  doesn't move the automatic schedule (as today).
- Lamps that are switched off again within a few minutes of power-on may not check in that
  run; this is accepted.
- The network time service is a standard public one (or the home router, if it offers one);
  the choice is made in the plan. Lamps have no battery-backed clock.
- How the status is structured for the new information follows the existing layout of the
  status reply (nested objects next to the existing install record), so existing readers
  are unaffected.
- The number of lamps per household is small (a few); spreading the first check over a few
  minutes is enough to avoid all lamps querying the server at once.
- Out of scope: keeping lights on across an update restart (follow-up spec), keeping
  information across restarts (Q3), signed firmware images (finding C3), authentication of
  the lamp's endpoints.

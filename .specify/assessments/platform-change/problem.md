# Problem Definition: Too little memory headroom for reliable OTA, now and in planned lamp variants

- **Slug**: platform-change
- **Created**: 2026-12-28
- **Inputs used**: intake.md, research.md, the owner's answer on planned lamps (2026-12-28)

## Problem Statement

The lamp's firmware has too little free working memory (heap) during its secure connections to
GitHub. Unattended updates therefore install only after several attempts, and crashes along the
way restart the lamp with its lights off. The owner plans more lamp variants with extra features
(pushbuttons and similar), which will use more memory on top of a margin that is already under
1.6 KB. The problem matters now because those variants are about to be built and must not inherit
the shortage.

The idea arrived as a solution ("exchange the base board"). The underlying problem is the memory
margin, on today's lamp and on the planned variants. A board change is one way to address it;
choosing between ways belongs to `/speckit-assess-shape`.

## Affected Users & Stakeholders

- **Users**: the owner, as the person living with the lamps. Lights switch off when a crash
  restarts the lamp during a version check while they're on (research: Market & Context).
- **Users**: the owner, as the developer. Failed installs need investigation, retries and
  sometimes a USB flash; each new feature has to be squeezed into the remaining memory
  (research: Users & Demand, Data & Constraints).
- **Stakeholders**: the owner, as the only decision maker, funder and maintainer. They named a
  board move as the preferred lasting fix and accepted the current margin only for release
  `v0.8.0` (research: Users & Demand).
- **Stakeholders**: other people using the lamps.
  [NEEDS CLARIFICATION: Will anyone other than the owner run the lamps? If so, failed updates
  and lights switching off would affect them without a developer nearby.]

## Goals

- **Reliable unattended updates:** an OTA check and install succeed without crashes and,
  normally, at the first attempt, as constitution Principle III expects of every release.
- **Lasting headroom:** the lamp has enough memory margin that features for the planned
  variants (pushbuttons and similar) fit without bringing the update failures back.
- **No crash-induced light changes:** the lights stay as commanded during update checks.
- **Behavior preserved:** today's lamp functions (relay over HTTP, Home Assistant link, Wi-Fi
  setup portal, status endpoints) keep working as specified in specs 002–005.

## Non-Goals

- Designing the variants' extra features (pushbuttons and so on); they get their own specs.
- Changing the lamp's functional behavior, its HTTP endpoints or its Home Assistant interface.
- Choosing a board or a memory-saving technique: that is `/speckit-assess-shape`'s job.
- Changing the release host (GitHub Releases) or the release versioning.
- [NEEDS CLARIFICATION: Is certificate validation (removing `setInsecure()`) in or out of scope?
  More headroom might allow it, but it is a separate security goal.]

## Success Metrics

- **OTA installs succeeding at the first attempt:** target N of N in a repeated install test
  [NEEDS CLARIFICATION: N, and the test conditions, such as after the HTTP load and broker
  reconnects of the spec 005 release gate] (baseline: `v0.7.0` at the 5th and at the 7th
  attempt, `v0.8.0` at the 3rd; research, from `test.md` and `fix.md`).
- **Crashes and restarts during checks and installs:** target 0 (baseline: 2 restarts in 21
  checks (OOM, `Exception (29)`), and 4 crashes before one successful install; `test.md`,
  `fix.md`).
- **Lowest free heap during each TLS session:** target at least 3–4 KB, the figure from the bug's
  follow-ups (baseline: 240 to 1,464 B; `fix.md`).
  [NEEDS CLARIFICATION: Is 3–4 KB enough once the variants' features are added, or should the
  target be a margin left after those features?]
- **Headroom for variants:** free heap and flash left with a variant's features added
  [NEEDS CLARIFICATION: the size of a typical variant's additions, or a reserve the owner wants
  (for example a percentage of RAM)] (baseline: about 32 KB free heap outside TLS; flash 51.9 %,
  static RAM 51.6 %; `test.md`).
- **Stalled TLS handshakes:** target 0 in a repeated check test (baseline: 2 to 4 of 10 checks
  before the redirect fix, none since in the recorded runs; `fix.md`).

## Cost of Inaction

Updates keep working only through retries. Installs take several attempts, and a crash during a
version check while the lights are on switches them off. A failed download never replaces the
installed firmware, so the lamp stays recoverable (`fix.md`). Each planned variant adds features
to the same margin. The likely result is that a variant's release stops installing by OTA, or
crashes more often, and has to be fixed by USB at the lamp. With more lamps that costs more each
time. The remaining heap optimizations on the current platform are untried, so how fast the
margin would run out is unknown (research: Evidence Against the Idea).

## Open Questions

- [NEEDS CLARIFICATION: Will anyone other than the owner run the lamps?]
- [NEEDS CLARIFICATION: Which extras will the variants have, and how many GPIOs and how much
  memory do they need?]
- [NEEDS CLARIFICATION: How much heap would the listed ESP8266 savings actually free? A cheap
  measurement.]
- [NEEDS CLARIFICATION: The first-attempt success target N and its test conditions.]
- [NEEDS CLARIFICATION: The headroom target: a fixed figure, or a reserve after the variants'
  features?]
- [NEEDS CLARIFICATION: Is certificate validation in scope?]
- Fit: answered, no requirement (the board sits in the wooden base plate; owner, 2026-12-28).
  [NEEDS CLARIFICATION: Must new hardware drive the existing relay shield and run on USB power?]
- [NEEDS CLARIFICATION: If more than one hardware type is used, would they coexist (two firmware
  builds and release assets)?]

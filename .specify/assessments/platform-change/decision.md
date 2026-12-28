# Decision: Memory headroom for reliable OTA and the planned lamp variants

- **Slug**: platform-change
- **Decided**: 2026-12-28
- **Verdict**: needs-clarification
- **Artifacts reviewed**: intake.md | research.md | problem.md | concept.md

> **Updates since this decision (2026-12-28), to be folded in when the decision is re-run:** the
> shortlist was widened beyond the ESP32 (`concept.md`, Option C with a board-neutral proof, and
> a new Option D). Fit in the bottle is no requirement; the lamp is a D1 mini with a v1 relay
> shield switching 230 V on COM/NO; the relay shield is optional; the proof starts on the owner's
> classic ESP32 DevKit (`research.md`). The verdict and the blocking memory proof are unchanged.

## Scorecard

| Criterion | Rating | Justification |
|-----------|--------|---------------|
| Problem validity | strong | Measured on the lamp: 240–1,464 B free heap during each TLS session; installs at the 3rd to 7th attempt; OOM and `Exception (29)` restarts that switch the lights off (research, from `fix.md`, `test.md`). The owner plans more variants and wants to avoid the shortage there. |
| Evidence strength | weak | Strong for the problem, weak for the fix that decides between options. The ESP32's heap margin during a GitHub TLS session and an OTA install, library support on its core, board fit and relay compatibility are all tagged ASSUMPTION. "Roughly ten times the free heap" has no measurement or source. The heap Option B would free is unmeasured too. |
| Value vs. inaction | strong | Inaction meets no goal and gets worse with every variant feature. Today's lamp stays recoverable (a failed download never replaces the firmware), so there is no urgency for the one lamp, but there is for the variants. |
| Feasibility / appetite | adequate | Option C fits a medium appetite (a few weeks). The contracts carry the core logic and 511 tests over; about 1,860 adapter lines are rewritten. The size is low to medium confidence: nothing has been measured on an ESP32. |
| Strategic fit | strong | Principle I's abstraction was made for exactly this; Principle III asks for a working OTA path on every release. It needs a MINOR amendment of Principle VIII, which names the ESP8266's limits. |
| Risk posture | adequate | The major risks are named, with mitigations sketched: WiFiManager workarounds, lights off from power-on (spec 004 FR-010), ESP8266 lamp fetching an ESP32 image, board fit, settings re-entry. None is mitigated by evidence yet; the concept's own proof is the mitigation. |

## Verdict & Rationale

**Needs-clarification**, one step short of go. The problem is real, measured and worth solving
(problem validity, value: strong), and Option C fits the project's architecture and constitution.
But the decision between Option C (new board) and Option B (save memory on the ESP8266) rests on
claims nobody has measured. How much heap does an ESP32-class board keep during a real GitHub
TLS download and OTA install? Does the board fit the bottle and drive the relay with the lights
off from power-on? The gate requires evidence strength of adequate or better for a go, so the
honest call is to get that evidence first. It is cheap: the concept's two-day proof is exactly
the missing research. If the proof confirms a clear margin, nothing else in the scorecard stands
in the way of a go.

## If needs-clarification

- **Blocking questions**:
  - [NEEDS CLARIFICATION: Measured on a bare ESP32-class board: the lowest free heap during a TLS
    session to `github.com` and the download host, and during a full OTA install of an image the
    size of `0.8.0` from GitHub Releases. Is it well above the 3–4 KB target, with room for the
    variants?]
  - [NEEDS CLARIFICATION: Which board (classic ESP32, ESP32-C3, ESP32-S3)? Does it fit the
    bottle, drive the existing relay module (logic level) and hold the relay off from power-on,
    with its boot-time pin levels known?]
  - [NEEDS CLARIFICATION: Does the owner have such a board at hand, or does one need to be
    bought for the proof?]
- **Not blocking, carry into the spec**: whether others will run the lamps; the variants'
  extras and pin needs; the first-attempt target N and its test conditions; the headroom
  target; certificate validation (out of scope by the concept); the WiFiManager workarounds on
  the ESP32 core.
- **Revisit stage**: research. Record the proof's measurements and the board facts in
  `research.md` (with datasheet sources where they can be fetched or supplied), then re-run
  `/speckit-assess-decide slug=platform-change`. If the proof shows no clear margin, revisit
  shape and weigh Option B again.

## If go — Handoff to `/speckit-specify`

Not applicable yet. The expected handoff after a positive proof, for reference only:

- **Problem**: too little heap during TLS for reliable unattended OTA, on today's lamp and the
  planned variants.
- **Chosen approach**: Option C, move to an ESP32-class board; retire the ESP8266 build; rebuild
  the one lamp before the first ESP32 release.
- **In scope / out of scope**: as in `concept.md` (behavior, endpoints, HA interface, release
  host and versioning unchanged; certificate validation, variant features and Option B's savings
  out).
- **Success metrics**: as in `problem.md` (first-attempt installs, zero crashes, TLS heap margin,
  headroom for variants, no stalled handshakes).
- **Carried-forward open questions**: the non-blocking list above.

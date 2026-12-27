# Decision: How the firmware produces JSON

- **Slug**: json-framework
- **Decided**: 2026-12-27 (revised the same day; the first verdict was `needs-clarification`
  because Option C rested on unverified library facts and unmeasured costs)
- **Verdict**: go
- **Artifacts reviewed**: intake.md, research.md (including the follow-up and its corrections),
  problem.md, concept.md (revised)

## Owner's input at the gate (2026-12-27)

- **Planned JSON work:** "not sure yet".
- **Preferred option:** Option C. In the owner's words: writing something new up is no cost
  anymore, the owner doesn't like hand-writing what existing solutions cover, and "if we should
  run into any unforeseen blockers we can still revert."
- **Next step:** the owner asked for the three blockers to be researched, then for the research
  to be corrected and shape and decide to be run again.
- **Confirmed after the go (2026-12-27):** after a side-by-side comparison of `/wifi/status`
  written by hand and with ArduinoJson, the owner confirmed Option C for maintainability alone.
  In the owner's words: "I want to avoid this messy custom json formatting." The goal is to
  retire the hand-written JSON formatting.

## Scorecard (Option C)

| Criterion | Rating | Justification |
|-----------|--------|---------------|
| Problem validity | adequate | Three escaping rules and the format strings, buffer arithmetic and number writers repeated for each body are code facts. There is no known defect, so the problem is maintenance cost and consistency, not a failure (problem.md). |
| Evidence strength | adequate | Checked library facts: 7.4.3, MIT, no exceptions, builds natively, 64-bit numbers correct. Flash +6,312 bytes, measured. Output differences shown byte by byte. Only the heap figure (about 1.2 KB per request) is an estimate from compiler-reported sizes, not measured on the lamp (research: Follow-up). |
| Value vs. inaction | adequate | Doing nothing breaks nothing, but leaves G2 and G3 unmet and keeps the hand-written code the owner explicitly wants gone. Future JSON work, reading included, would reuse the library. |
| Feasibility / appetite | strong | A working prototype of `/ota/status` exists (research: Follow-up). A medium appetite covers four bodies, the test rewrite, the pin and one on-device check, converted one body per step. |
| Strategic fit | adequate | Principle I: builds without Arduino headers. Principle III: 50.4 % flash, well inside the OTA budget. Principle VIII: the transient heap use is a documented, accepted cost, to be confirmed on the device. Pinned like WiFiManager and PubSubClient. |
| Risk posture | adequate | Every key risk is identified, with a mitigation. Heap: small, short-lived, and its worst case (a failed update check) is recorded and retried, the lamp keeps its firmware; one on-device check confirms it. Changed bytes: readers parse JSON, and the tests get rewritten. Discovery config: checked first. |

## Verdict & Rationale

**go, for Option C.** The first verdict was `needs-clarification` because the evidence was weak:
the library facts were unverified, and the flash, heap and output were unknown. The follow-up
research answered all three:
- **Flash** is a small, measured cost.
- **No extra logic** is needed: the escaping gap can't be reached, because inputs are already
  checked.
- **The output** parses the same.

The first record's claim that heap trouble could leave lamps unable to fetch a fixing release
was overstated for a short-lived 1 KB, and research.md corrects it.

What remains are costs the owner accepts, not blockers:
- rewritten byte-exact tests;
- the library's layout (`\r\n`, nested objects expanded);
- one pinned dependency;
- one on-device heap check.

C is the only option that meets all four goals.

**On "we can still revert":** this holds as long as the OTA path works. Here the worst plausible
failure is a failed, retried update check, not a broken lamp. The on-device check before release
still stays mandatory.

## If needs-clarification

Not applicable.

## If go — Handoff to `/speckit-specify`

- **Problem**: the firmware writes every JSON body by hand. That means three escaping rules, and
  format strings, buffer-size arithmetic and 64-bit number writers repeated for each body. Every
  new body or field repeats that work.
- **Chosen approach**: Option C. The four JSON outputs are built with ArduinoJson 7 (7.4.3,
  pinned exactly), in pure core code that still compiles in `-e native`. The four outputs are:
  - `/ota/status` (`lib/OtaStatusJson/`)
  - `/wifi/status` (`lib/WifiStatusJson/`)
  - `/ha/status` (`lib/HaStatusJson/`)
  - the HA discovery config (`lib/HaLink/HaMessages`)

  Converted one body per step, each independently testable. Suggested order: `/ota/status`
  first, since a prototype exists, and the discovery config with its byte check before the
  others.
- **In scope**:
  - building the four outputs with the library;
  - removing the hand-written escape loops, number writers, format strings and buffer-size
    constants they no longer need;
  - rewriting the byte-exact tests against the new layout;
  - measuring flash for each step;
  - one on-device check of heap health and a successful update check.
- **Out of scope**:
  - reading JSON;
  - changing fields, meanings or endpoints;
  - keeping the old byte layout with a custom writer;
  - a static-buffer allocator, unless the on-device check needs one;
  - nlohmann/json;
  - the enum-to-name functions and the "value or `null`" logic.
- **Success metrics**:

  | Metric | Baseline | Target |
  |---|---|---|
  | Ways of putting text into JSON | 3 | 1 (the library's), plus the existing `sanitizeText()` for outside text |
  | Hand-written JSON format strings and buffer-size constants in the four formatters | present in all four | 0 |
  | Flash | 520,569 B | reported per step, well inside 1,044,464 B; first step about +6.3 KB |
  | Free heap and largest free block after many status requests | not measured | still large, and an update check succeeds, on the lamp |
  | JSON validity defects | 0 | 0 |
  | Outputs | the current bodies | parse to the same JSON as today's, pinned by the rewritten tests |

- **Carried-forward open questions**:
  - Does the HA discovery config match byte for byte with compact output? If not, are the
    differences acceptable to Home Assistant?
  - Do any readers of the status endpoints compare bytes or lines (none known)?
  - Is reading JSON planned (owner: "not sure yet")? It isn't needed for this feature.
  - How much flash do the other three bodies add beyond the first 6.3 KB?
  - Does the library build in PlatformIO's `-e native` test runner without warnings?

# Problem Definition: How the firmware produces JSON

- **Slug**: json-framework
- **Created**: 2026-12-27
- **Inputs used**: intake.md, research.md

## Problem Statement

The idea arrived as a solution ("use an established JSON library such as nlohmann"). The
problem underneath it, as research supports it:

The developer who maintains the firmware writes every JSON body by hand. Each one needs its
own buffer-size arithmetic, and texts are escaped by different rules. Some fields stay valid
only because their input is assumed never to contain `"`, `\` or control characters. So each
new JSON body or field repeats work and carries a risk of invalid output. Research found **no
defect caused by this so far**, so the problem is a cost and a latent risk, not a present
failure. Whether it matters now depends on how much JSON work is coming, which is still open.

## Affected Users & Stakeholders

- **Users**
  - **The firmware developer (project owner)**: writes and tests a new formatter, its buffer
    sizes and its escaping for each JSON body. That has happened four times in four features
    (research: Prior Art).
  - **Readers of the JSON**: Home Assistant (MQTT discovery config) and the people or scripts
    that read `/ota/status`, `/wifi/status` and `/ha/status`. They would be hurt if a body
    were ever invalid, or if its content changed under them (research: Data & Constraints).
- **Stakeholders**
  - **The project owner**: decides, and merges every change.
  - **The lamps in the field**: every merge into `main` reaches them by unattended OTA, so any
    change to flash or heap use affects devices nobody is watching (CLAUDE.md, constitution
    Principle III).

## Goals

- **G1:** Every JSON body the firmware sends is valid JSON for any value its fields can hold,
  not only for the values seen so far.
- **G2:** One clear, documented rule for putting text into JSON, used everywhere.
- **G3:** Adding a JSON body or field costs the developer less than it does today.
- **G4:** Margins stay intact: the OTA image still fits beside the running one, and the
  largest free heap block still leaves room for the HTTPS client (about 17 KB in one block).

## Non-Goals

- Parsing JSON: the firmware parses none today (research: Prior Art). This changes only if a
  planned feature adds parsing (see open questions).
- Changing what the JSON bodies say (fields, meanings, endpoints) or the HA discovery
  contents, beyond what G1 requires.
- Adopting a particular library for its own sake, or for consistency with other projects.
- Reworking the core/adapter structure or the test framework.

## Success Metrics

- **Text rules (G2):** the number of different ways text is put into JSON (baseline: 3, which
  are replace with `?`, escape with `\`, and none for fields assumed safe; research: Prior Art).
- **Fields that rely on assumptions (G1):** the number of string fields whose validity rests on
  an assumption about their input rather than on escaping (baseline: unknown; at least the
  release versions in `/ota/status` and the error texts sanitized by `sanitizeText()`).
- **Defects (G1):** JSON-validity defects reported (baseline: 0 known).
- **Effort for a new body (G3), qualitative or by line count:** baseline is one formatter of
  58–166 lines plus 6–15 tests, and its buffer-size constants (research: Prior Art).
- **Flash (G4):** baseline 519,225 of 1,044,464 bytes on 2026-12-22, which predates spec 004
  (research: Data & Constraints).
- **Heap (G4):** baseline 29.4 KB largest free block at idle, 20.1 KB after an HTTPS check,
  measured on the lamp on 2026-12-22.
- **Unchanged output:** the existing native tests of the four JSON bodies pass unchanged, or
  each difference is listed and accepted (baseline: 41 `TEST` macros).

## Cost of Inaction

Nothing breaks: the four formatters stay as they are, tested, and no defect is known. The
costs are these:
- the manual work comes back with every new JSON body or field;
- the three escaping rules stay in use, and a future field may silently rely on "this input
  never contains a quote" and produce invalid JSON when it does.

How much that weighs depends on how much JSON work is ahead. If little is planned, the cost of
inaction is close to zero, and any change mostly brings risk: flash, heap, a new pinned
dependency, and an OTA rollout to every lamp.

## Open Questions

- [NEEDS CLARIFICATION: Is any work planned that adds JSON, especially parsing (for example a
  remote-control app, MQTT JSON payloads, a JSON release manifest)? This decides whether the
  problem is worth solving now.]
- [NEEDS CLARIFICATION: Was the idea triggered by a concrete pain (a specific body, an
  escaping worry, the effort of the last feature) or by general hygiene?]
- [NEEDS CLARIFICATION: Current flash, RAM and heap figures on `develop` after spec 004.]
- [NEEDS CLARIFICATION: Which string fields today rely on an input assumption instead of
  escaping? A full list sets the G1 baseline.]
- [NEEDS CLARIFICATION: Must the existing bodies stay byte for byte the same (key order,
  whitespace), or is equivalent JSON acceptable to Home Assistant and other readers?]

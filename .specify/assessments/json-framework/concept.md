# Concept: How the firmware produces JSON

- **Slug**: json-framework
- **Created**: 2026-12-27 (revised 2026-12-27 after the follow-up research; the first version
  recommended Option B)
- **Recommended option**: C, an embedded JSON library (ArduinoJson 7)

## Options

### Option A: Do nothing

- **Sketch**: The four hand-written formatters stay. Each new JSON body is written the same way
  again.
- **Appetite**: none.
- **Trade-offs**:
  - Wins: no risk, no change for readers, no rollout.
  - Sacrifices:
    - Three escaping rules remain, so G2 is unmet.
    - Each new body repeats the format string, buffer arithmetic and number writers, so G3 is
      unmet.
    - The owner explicitly doesn't want to keep hand-writing what a standard solution covers.
- **Rabbit holes**: none.

### Option B: One in-house rule for text in JSON

- **Sketch**: Keep the hand-written formatters, but give them one shared, tested escaping
  helper. No new dependency.
- **Appetite**: small (days).
- **Trade-offs**:
  - Wins: meets G1 and G2, no heap, no flash change, bytes unchanged.
  - Sacrifices:
    - G3 stays unmet: format strings, buffer sizes and number writers are still hand-written
      for every body.
    - It improves the home-made solution instead of replacing it, which is the opposite of what
      the owner asked for.
- **Rabbit holes**: replacing with `?` or escaping changes lengths and the buffer caps.

### Option C: An embedded JSON library (ArduinoJson 7)

- **Sketch**: The formatters stop writing JSON text by hand. They fill a JSON document with
  ArduinoJson and let it write the text. What changes for readers:
  - The fields, meanings and endpoints stay the same.
  - The status bodies keep their pretty layout but with the library's `\r\n` line endings and
    nested objects on their own lines; they parse to the same JSON as before.
  - The HA discovery config stays compact.

  ArduinoJson 7.4.3 is the candidate: MIT license, no exceptions needed, builds natively, and
  writes 64-bit numbers correctly (research: Follow-up, Blocker 1). nlohmann/json isn't a
  candidate (research: Evidence Against).
- **Appetite**: medium (up to a few weeks) as a budget. That covers:
  - four bodies;
  - rewriting their byte-exact tests (41 `TEST` macros);
  - pinning the library;
  - the on-device check.
- **Trade-offs**:
  - **Wins:**
    - G2 and G3: one standard writer for every body. The escape loops, the 64-bit number
      writers, the format strings and the buffer-size constants go away.
    - G1 to the same level as today: the library escapes `"` and `\`, and control characters
      can't reach the JSON because every input is generated, validated or sanitized before it
      is formatted (research: correction under Blocker 1).
    - Any later JSON work, reading JSON included, can use the same library.
  - **Sacrifices** (G4, measured or estimated):
    - About +6.3 KB of flash for the first body (526,881 of 1,044,464 bytes, 50.4 %), measured.
    - About 1.2 KB of heap per request, borrowed and returned at once, estimated, where none is
      used today.
    - One more pinned dependency.
  - **Risk:** low.
    - The heap use is small and short-lived.
    - Its worst case is a failed update check that the lamp records and retries; it keeps its
      firmware (research: correction under Blocker 2).
    - One on-device check confirms this before release.
- **Rabbit holes**:
  - **Keeping the old bytes:** it is tempting to write a custom writer just to keep `\n` and the
    old nesting. Accept the library's layout instead.
  - **Avoiding the heap:** it is tempting to add a static-buffer allocator before the measurement
    shows a need. Add it only if the on-device check does.
  - **The discovery config:** the HA discovery config's exact payload is pinned by a test and
    read by Home Assistant. Check it first, since it may already match.
  - **Converting everything at once:** convert one body per step, each independently testable
    (Principle V).
  - **Gold-plating:** reworking the enum names or the "value or `null`" logic is not JSON logic.
    Leave it alone.

## Recommendation

**Option C.** It is the only option that meets all four goals:
- **G1 and G2:** one standard writer with uniform escaping, and inputs that are already checked.
- **G3:** no hand-written JSON for future bodies.
- **G4:** flash +6.3 KB of about 520 KB free, and small, short-lived heap use whose worst case
  is recoverable.

The follow-up research removed the two objections that made B look better:
- the escaping gap needs no extra logic;
- the heap risk was overstated.

The remaining costs are rewritten tests, a pinned dependency and one on-device check. The owner
judged writing effort no longer to be a cost, and doesn't want hand-written code where a
standard solution exists. Under those conditions, C is better than B, because B keeps exactly
the hand-written code the owner wants to remove.

## Out of Scope (for the recommended option)

- Reading JSON. The library would allow it, but no feature asks for it yet.
- Changing fields, meanings, endpoints or the HA discovery contents.
- Keeping the old byte layout of the status bodies by any custom writer.
- A static-buffer allocator, unless the on-device check shows a need.
- nlohmann/json, and any library other than ArduinoJson unless specification finds a blocker.
- Changing the enum-to-name functions or the core/adapter structure.

## Assumptions to Validate

- **Readers accept the new layout.** The readers of `/ota/status`, `/wifi/status` and
  `/ha/status` parse JSON rather than compare bytes or lines. No byte-comparing reader is known.
- **The discovery config stays acceptable to Home Assistant.** It matches byte for byte with
  compact output, or its differences are accepted.
- **The other three bodies add little flash** beyond the 6.3 KB, because they share the library
  code. To be measured per step.
- **The lamp's heap stays healthy after many requests.** The free heap and largest free block
  stay large, and an update check still succeeds (on-device check).
- **The library builds in `-e native` inside the PlatformIO test runner,** not only in the
  standalone host harness, and without warnings that hide test results (CLAUDE.md pitfall).

# Validation — 0.2
Baseline: 4f8906542f002746435b3f167aa3b3cb9a7dd5f1.
No remote writes or publication. No local PC access from this cloud session.
Generated previews use a partial read-only source checkout, so templates
number two and the native/source inventory is not exhaustive.

Passed:
- 15 Python unit tests (DB integrity, bridge, asset planning, invalid inputs,
  normalized plugin planning, cache reuse, materials, physics, GLB and decoder plans).
- Canonical database parity for both ports: exact original three JSON files,
  936 forms, 540 payloads, 246 patterns, 228 dynamic presets (including
  imported content), unique symbolic IDs and resolved plan references.
- Direct C++20 builds with -Wall -Wextra -Werror: Essence and portable catalog/
  runtime test on both targets. Each form/recipe compiles as a single-cell
  portable definition; trigger branch costs, virtual record reuse/conflicts,
  persistent handle refresh, and 500 dynamic summon slots tested.
- Whole-build cache reuse, output hash equality, changed-output invalidation unit test.
- Real Blender 4.3.2 synthetic rig (two named bones, animated bloom from
  frames 1–30) exported to GLB for each target, bone nodes and animation
  inspected; all four jobs successfully cached. Synthetic mesh GLB export
  succeeded. No actual user assets were available in the cloud.
- No static numeric record identifiers allocated.

Not passed or not run:
- CMake unavailable; direct compiler used for standalone native tests.
- No installed game SDKs, actual Papyrus or redscript compile, game runtime
  test, actual plugin conversion, NIF/HKX/REDengine writer or target shader and
  physics cooking test. External adapter interfaces are implemented, not
  the proprietary binary codecs. Target export remains blocked.
- 2,197 unresolved target bindings per preview; 284 original native
  declarations require adaptation. Eight original Essence APIs adapted,
  six lifecycle and seven catalog APIs added; native SDK registration is
  unverified. The shared compiler handles a cardinal-grid subset, not
  complete Starfield runtime parity. Imported recipes retain source data
  and are unpriced if no canonical cost; unknown effects are not executed.
- No game installation. No GitHub publication. Original raw sources not modified.

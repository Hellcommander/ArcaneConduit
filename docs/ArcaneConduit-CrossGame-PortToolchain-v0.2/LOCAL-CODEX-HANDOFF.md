# Arcane Conduit cross-game ports — private local Codex handoff

Author: Arendeth. User requests private delivery, **no GitHub pushes or publication**.

## Resume in the local Windows workspace
Open the existing Arcane Conduit source checkout in local Codex. Extract
`ports/` from this ZIP into the checkout after reviewing any existing changes.
Do not overwrite uncommitted work. Preserve original source assets, do not
install into live games until tests pass and the user requests installation.
Use the user's local AI-assisted toolkit and existing build/asset workflows.
The generated preview is for inspection, not an installable mod.

Current upstream read-only reference: Hellcommander/ArcaneConduit,
commit 4f8906542f002746435b3f167aa3b3cb9a7dd5f1. This cloud workspace had
only a partial source snapshot, not the complete local checkout. The canonical
compiled JSON database is included in both previews; regenerate from local
source before integrating. Check for newer local content and preserve it.

## Next work, in priority order
1. Inspect the actual local source tree, raw asset locations and installed tools.
   Regenerate the full database/templates and compare against preview.
2. Build and test both portable runtime targets; integrate with full MadScience
   shared code, fill missing native ABIs and script behavior using actual
   target engine APIs. Do not copy Starfield offsets.
3. Implement true engine effect bindings, dynamic forms/resources, save-safe
   identities, grid relay/patch/progression parity, recipe pricing, actor-owned
   Essence and summons. Prefer runtime definitions and pooled shared resources;
   use a minimal static plugin only where the engine requires it.
4. Export actual user-owned Starfield raw weapon, summons and spell assets.
   Implement decoder/encoder contracts for mesh/NIF (including external geometry),
   skeleton, animation, texture, material, VFX and physics. Retarget bones,
   validate animations, physics, shader/texture paths and first-person sights.
   Preserve original source and record dependencies for incremental builds.
5. Convert plugin records from a game-aware export; create actual Skyrim and
   Cyberpunk native records only after validating all references. Verify
   ESL eligibility against selected runtime and avoid permanent IDs for
   per-character crafted spells; do not copy raw Starfield FormIDs.
6. Compile SKSE SE/AE and RED4ext DLLs and Papyrus/redscript with the installed
   version-matched SDKs; build staged mods and test in both games.
7. Keep changes local/private, update TODOS and test logs; no publishing.

## Build commands
```powershell
python ports/port.py build --repo . --target both --out D:/ArcanePorts/port-001
python -m unittest discover -s ports/tests -v
python ports/port.py scan-assets --raw D:/Path/To/Owned/RawAssets
```
See ports/README.md and ports/TODO.md for the adapter arguments and known gaps.

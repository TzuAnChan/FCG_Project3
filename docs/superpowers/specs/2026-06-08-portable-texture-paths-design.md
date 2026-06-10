# Portable Texture Paths in Saved Patches — Design Spec

**Date:** 2026-06-08
**Context:** `Save UV Patch` stores each layer's `texture_path` as the **absolute** path returned by the file dialog. On another machine (e.g. a grader's PC, or a zip extracted elsewhere) those paths don't exist, so textures fail to load. Deliverable is a zip of the runnable folder (containing `res/`), extracted and run elsewhere.

---

## Goal

Make saved patches portable: on save, **copy each referenced texture into `res/textures/`** and record a **relative** path (`res/textures/<filename>`) in the patch JSON. On load, the relative path resolves against the working directory — the same convention the app already uses for `./res/shaders/...` and `res/models/...`, so it works wherever the runnable folder is.

---

## Scope / Decisions (locked)

- **Approach A1 — auto-copy on save.** User keeps picking textures from anywhere; `Save UV Patch` copies them into `res/textures/` and writes relative paths.
- **No backward compatibility.** Old patches with absolute paths get no special fallback handling. Clean break.
- **Destination is fixed** at `res/textures/` (not configurable).
- **Name collisions** (different source file, same filename, target already exists): print a console warning and append a numeric suffix; the JSON path uses the suffixed name.

---

## Save logic (only `UVPatchStore::SaveLayers`)

For each layer with a non-empty `texturePath`:

1. `filename = std::filesystem::path(layer.texturePath).filename()`.
2. Ensure `res/textures/` exists (`std::filesystem::create_directories("res/textures")`).
3. Compute `dest = "res/textures/" / filename`.
4. **Resolve the destination name:**
   - If `dest` does **not** exist → use `dest`; copy source → dest.
   - If `dest` exists and is the **same file** as the source (`std::filesystem::equivalent`, guarded by try/catch) → it's already there (e.g. re-saving a loaded texture); use `dest`, no copy.
   - If `dest` exists and is a **different** file → **collision**: print `std::cerr`/`std::cout` warning, then find the lowest free `"<stem>_<n><ext>"` (n = 1, 2, …) under `res/textures/`, copy source there, and use that name.
5. Copy with `std::filesystem::copy_file(source, chosenDest, overwrite_existing)` only in the copy cases above; wrap in try/catch — on failure, log a warning and still write the relative path (best effort).
6. Write `obj["texture_path"] = "res/textures/<chosenFilename>"` (forward slashes), **not** the absolute path.

The in-memory `LayerData.texturePath` is not mutated (current session keeps rendering from the already-loaded texture; the relative path only lives in the JSON).

---

## Load logic

**No change.** `MainScene::LoadUVPatch` already calls `stbi_load(layer.texturePath.c_str(), …)`. With a relative `res/textures/<filename>` stored, `stbi_load` resolves it against the working directory. Re-edit / re-save of a loaded layer is idempotent (its `texturePath` is now `res/textures/<filename>`, so step 4 hits the "same file" branch and keeps the name).

---

## Edge cases

- `res/textures/` may not exist on a fresh extract (git/zip omit empty dirs) → always `create_directories` before copying.
- Collision suffix scheme: `foo.png` → `foo_1.png`, `foo_2.png`, … (suffix before extension), first free name wins.
- Source file missing at save time → copy throws; caught → warn, still write `res/textures/<filename>` (best effort).
- No-extension texture filenames are handled the same way (stem = whole name).

---

## Out of Scope (YAGNI)

- Backward-compat / absolute-path fallback on load.
- Configurable destination folder.
- De-duplicating identical content under different filenames (collision is by filename only, as specified).
- Embedding textures in the JSON.

---

## Verification (manual; no test framework)

1. **Save bundling:** pick a texture from an arbitrary folder (e.g. Desktop) → build a layer → Save Patch. Confirm the file now exists under `res/textures/`, and the patch JSON's `texture_path` reads `res/textures/<filename>` (relative).
2. **Collision:** load two different image files that share a filename into two layers → Save → confirm a console warning and that `res/textures/` contains `name.ext` and `name_1.ext`, and the JSON paths match those names.
3. **Portability (the real test):** copy the entire runnable folder (the one containing the exe + `res/`) to a different path (or zip → extract elsewhere) → run → Load that patch → textures display correctly.
4. **Idempotent re-save:** Load a patch, re-edit a layer, Save again → no duplicate/suffixed copy is created for the already-bundled texture.
5. Release x64 builds with 0 errors.

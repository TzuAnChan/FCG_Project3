# Portable Texture Paths Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** On `Save UV Patch`, copy each layer's texture into `res/textures/` and store a relative `res/textures/<name>` path, so patches load on any machine (zip extracted elsewhere) — the same working-directory-relative convention the app already uses for shaders/models.

**Architecture:** One self-contained helper in `UVPatchStore.cpp` bundles a texture into `res/textures/` (creating the dir, handling same-name collisions by **content**) and returns the relative path. `SaveLayers` writes that relative path instead of the absolute one. Load needs no change (`stbi_load` already resolves the stored path against the working directory).

**Tech Stack:** C++17 `<filesystem>`, nlohmann::json, stb_image. Built with Visual Studio 2022 (MSBuild).

---

## Testing Note (read first)

No automated test framework. Verification is **build success** (Task 1, build-only agent OK) plus **manual checks** including the critical portability test (Task 2, human only).

### Build command

Run from `D:\CG_res\CG_P3\FCG_Project3`:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" cg-gui.sln /p:Configuration=Release /p:Platform=x64 -v:minimal
```

Expected: `Build succeeded.`, `0 Error(s)`.

**Indentation:** `src/` uses tabs (this file, `UVPatchStore.cpp`, uses 4-space indentation inside — match the existing style of that file).

---

## Refinement vs spec

The spec described the "already there" check as same-file (path equivalence). This plan uses **content comparison** instead: the in-memory `LayerData.texturePath` is not mutated on save, so a freshly-loaded texture keeps its absolute path; a path-equivalence check would treat every re-save as a new collision and spam `_1`, `_2`, … Content comparison reuses the bundled copy when bytes match, and only suffixes when the same filename holds genuinely different content — which is exactly the user's intent ("collision = a different texture").

---

## File Structure

| File | Responsibility | Change |
|------|----------------|--------|
| `src/Component/UVPatchStore.cpp` | Patch save/load (JSON) | Add a texture-bundling helper; `SaveLayers` writes the relative bundled path. Load unchanged. |

No header / signature / caller changes. Load path (`MainScene::LoadUVPatch`) is untouched.

---

## Task 1: Bundle textures into `res/textures/` on save

**Files:**
- Modify: `src/Component/UVPatchStore.cpp` (includes, new helper, `SaveLayers`)

- [ ] **Step 1: Add the required includes**

Find:

```cpp
#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>

using json = nlohmann::json;

namespace CG {
```

Replace with:

```cpp
#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <iterator>
#include <iostream>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {
    // Byte-for-byte content comparison (size first, then contents).
    bool FilesEqual(const fs::path& a, const fs::path& b) {
        std::error_code ec;
        if (!fs::exists(a) || !fs::exists(b)) return false;
        auto sa = fs::file_size(a, ec); if (ec) return false;
        auto sb = fs::file_size(b, ec); if (ec) return false;
        if (sa != sb) return false;
        std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
        if (!fa || !fb) return false;
        return std::equal(std::istreambuf_iterator<char>(fa), std::istreambuf_iterator<char>(),
                          std::istreambuf_iterator<char>(fb));
    }

    // Copy a texture into res/textures/ and return the relative path to store in
    // the patch ("res/textures/<name>"). Collisions are resolved by content:
    //   - identical content already bundled -> reuse that name (no copy)
    //   - same name, different content       -> console warning + append _1, _2, ...
    // Empty input -> "".
    std::string BundleTextureToRes(const std::string& srcPath) {
        if (srcPath.empty()) return "";
        std::error_code ec;
        fs::path src(srcPath);
        fs::path destDir("res/textures");
        fs::create_directories(destDir, ec);

        fs::path dest = destDir / src.filename();

        if (fs::exists(dest)) {
            if (FilesEqual(src, dest))
                return "res/textures/" + dest.filename().string();   // already bundled

            // Collision: same filename, different content. Find a free or identical suffix.
            std::string stem = src.stem().string();
            std::string ext  = src.extension().string();
            for (int n = 1; ; ++n) {
                fs::path cand = destDir / (stem + "_" + std::to_string(n) + ext);
                if (FilesEqual(src, cand))
                    return "res/textures/" + cand.filename().string();
                if (!fs::exists(cand)) { dest = cand; break; }
            }
            std::cerr << "[SaveLayers] texture name collision on '"
                      << src.filename().string() << "'; saving as '"
                      << dest.filename().string() << "'\n";
        }

        fs::copy_file(src, dest, fs::copy_options::overwrite_existing, ec);
        if (ec)
            std::cerr << "[SaveLayers] could not copy texture '" << srcPath
                      << "' into res/textures (" << ec.message()
                      << "); writing relative path anyway\n";

        return "res/textures/" + dest.filename().string();
    }
}

namespace CG {
```

- [ ] **Step 2: Use the bundled relative path in `SaveLayers`**

Find:

```cpp
        for (const auto& layer : layers) {
            json patch = json::array();
```

Replace with:

```cpp
        for (const auto& layer : layers) {
            std::string relTexPath = BundleTextureToRes(layer.texturePath);
            json patch = json::array();
```

Then find:

```cpp
            json obj = {
                {"texture_path", layer.texturePath},
                {"face_set", faceArr},
                {"patch", patch}
            };
```

Replace with:

```cpp
            json obj = {
                {"texture_path", relTexPath},
                {"face_set", faceArr},
                {"patch", patch}
            };
```

- [ ] **Step 3: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`. (If `<filesystem>` needs the C++17 flag, the project already builds C++17 — no project change expected.)

- [ ] **Step 4: Commit**

```powershell
git add src/Component/UVPatchStore.cpp
git commit -m "fix: bundle textures into res/textures and store relative paths on save"
```

---

## Task 2: Manual verification (human)

**Files:** none (runtime verification). A build-only agent cannot do this.

- [ ] **Step 1: Save bundling + relative path**

Run the app. Load a model, build a layer, **Load Texture** from an arbitrary folder (e.g. Desktop), Confirm, then **Save Patch**. Confirm: the texture now exists under `res/textures/`, and opening the saved patch `.json` shows `"texture_path": "res/textures/<filename>"` (relative, not absolute).

- [ ] **Step 2: Collision → warning + suffix**

Load two *different* image files that happen to share a filename into two separate layers, **Save Patch**. Confirm a `[SaveLayers] texture name collision …` line appears in the console, `res/textures/` contains both `name.ext` and `name_1.ext`, and the two layers' `texture_path` values in the JSON point to those respective names.

- [ ] **Step 3: Idempotent re-save**

With a saved patch loaded (or right after saving), **Save Patch** again to the same/new file. Confirm NO new suffixed duplicate is created in `res/textures/` for the already-bundled texture (content match reuses the name).

- [ ] **Step 4: Portability (the demo-critical test)**

Copy the **entire runnable folder** (the directory containing `cg-gui.exe` and `res/`) to a different location — or zip it and extract elsewhere. Run the exe there, **Load Patch**, and confirm the textures display correctly (paths resolve relative to the new working directory).

- [ ] **Step 5:** Release x64 builds with 0 errors.

---

## Self-Review (completed during authoring)

- **Spec coverage:** auto-copy into `res/textures/` (Step 1 helper), relative path in JSON (Step 2), collision warning + suffix (helper), `create_directories` for missing dir (helper), best-effort on copy failure (helper), load unchanged (no task needed — documented). All spec requirements map to a task. ✅
- **Scope:** only `UVPatchStore.cpp`; no load-side / signature / caller change; no configurable destination; no backward-compat fallback — matches spec Out-of-Scope. ✅
- **Refinement noted:** content comparison instead of path-equivalence, to prevent duplicate-suffix spam on repeated same-session saves (documented above). ✅
- **Placeholders:** none — complete helper + exact before/after edits. ✅
- **Consistency:** helper returns `"res/textures/<name>"`; `SaveLayers` stores it in `texture_path`; `LayerData.texturePath` (the source) is read but not mutated; `LoadUVPatch`'s existing `stbi_load(texturePath)` consumes the relative path. ✅

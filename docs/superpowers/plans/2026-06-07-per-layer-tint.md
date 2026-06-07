# Per-Layer Grayscale × Base Color (Tint) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give each confirmed layer a Tint toggle + Base Color so its texture renders as grayscale × base color, in Per-Layer Opacity render mode.

**Architecture:** Mirror the existing per-layer **opacity** data flow exactly across 5 touch points (shader → `UVPatchStore::LayerData` + JSON → `TriMesh` → `MainScene` → `ControlWindow` UI). Tint is applied in the fragment shader after texture sampling, before lighting, using Rec.601 luminance.

**Tech Stack:** C++17, OpenGL 4.3 / GLSL 430, Dear ImGui, nlohmann::json, stb_image, GLM. Built with Visual Studio 2022 (MSBuild).

---

## Testing Note (read first)

This codebase has **no automated test framework** (no test target, no test files). The feature is GLSL + OpenGL + ImGui — not unit-testable without a harness, and adding one is out of scope (YAGNI). Verification gates in this plan are therefore:

1. **Build succeeds** after each task (compile-level correctness).
2. **Manual visual check** in the running app (final task).
3. **JSON round-trip inspection** of a saved patch file (final task).

This is a deliberate, honest adaptation of TDD to a graphics codebase with zero existing test infrastructure — not an oversight.

### Build command (used in every task)

Run from `D:\CG_res\CG_P3\FCG_Project3`:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" cg-gui.sln /p:Configuration=Release /p:Platform=x64 -v:minimal
```

Expected on success: `Build succeeded.` with `0 Error(s)`. A post-build event syncs `res/` (including shaders) to the output directory, so shader edits take effect after a rebuild.

**Indentation:** every file in `src/` uses **tabs**. Match the surrounding indentation when inserting code.

---

## File Structure

| File | Responsibility | Change |
|------|----------------|--------|
| `res/shaders/mesh_uv_frozen_opacity.fp` | Per-Layer Opacity fragment shader | Add `uTintEnabled` / `uBaseColor` uniforms + tint block |
| `src/Component/UVPatchStore.h` | Layer data model | Add `tintEnabled`, `baseColor` fields |
| `src/Component/UVPatchStore.cpp` | JSON save/load | Persist the two new fields (non-default only) |
| `src/Component/TriMesh.h` | GPU layer state + interface | `FrozenLayer` fields, uniform IDs, setter decl |
| `src/Component/TriMesh.cpp` | Rendering + uniform upload | Query uniforms, upload per layer, implement setter |
| `src/Scene/MainScene.h` | Scene API | `SetFrozenLayerTint` decl |
| `src/Scene/MainScene.cpp` | Scene logic + load-restore | Implement setter, restore tint on load |
| `src/Window/ControlWindow.cpp` | Layers tab UI | Tint checkbox + color picker per row |

---

## Task 1: Data model + persistence (`UVPatchStore`)

**Files:**
- Modify: `src/Component/UVPatchStore.h:22`
- Modify: `src/Component/UVPatchStore.cpp` (SaveLayers ~line 25, LoadLayers ~line 52)

- [ ] **Step 1: Add fields to `LayerData`**

In `src/Component/UVPatchStore.h`, the struct currently ends with `float opacity = 1.0f;`. Add two fields after it:

```cpp
            float     opacity       = 1.0f;
            bool      tintEnabled   = false;
            glm::vec3 baseColor     = {1.0f, 1.0f, 1.0f};
```

(`glm/glm.hpp` is already included at the top of this header.)

- [ ] **Step 2: Write the fields in `SaveLayers`**

In `src/Component/UVPatchStore.cpp`, find the opacity block inside the per-layer loop:

```cpp
            if (layer.opacity != 1.0f)
                obj["opacity"] = layer.opacity;
```

Add immediately after it:

```cpp
            if (layer.tintEnabled)
                obj["tint_enabled"] = layer.tintEnabled;
            if (layer.baseColor != glm::vec3(1.0f))
                obj["base_color"] = { layer.baseColor.x, layer.baseColor.y, layer.baseColor.z };
```

(GLM's `operator!=` for `vec3` returns a single `bool` — true if any component differs.)

- [ ] **Step 3: Read the fields in `LoadLayers`**

In the `if (j.contains("layers"))` branch, find:

```cpp
                layer.opacity = layerJson.value("opacity", 1.0f);
```

Add immediately after it:

```cpp
                layer.tintEnabled = layerJson.value("tint_enabled", false);
                if (layerJson.contains("base_color")) {
                    const auto& bc = layerJson["base_color"];
                    layer.baseColor = glm::vec3(bc[0].get<float>(), bc[1].get<float>(), bc[2].get<float>());
                }
```

(Only this branch needs it — `SaveLayers` always writes the `"layers"` array. The legacy `"patch"` branch is for pre-existing single-patch files that predate tint; their defaults of false/white are correct.)

- [ ] **Step 4: Build**

Run the build command above.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 5: Commit**

```powershell
git add src/Component/UVPatchStore.h src/Component/UVPatchStore.cpp
git commit -m "feat: add tint fields to LayerData with save/load"
```

---

## Task 2: Fragment shader (`mesh_uv_frozen_opacity.fp`)

**Files:**
- Modify: `res/shaders/mesh_uv_frozen_opacity.fp`

- [ ] **Step 1: Add the uniforms**

Find:

```glsl
uniform float     uOpacity = 1.0;
uniform vec2      uRepeat  = vec2(1.0, 1.0);
```

Replace with:

```glsl
uniform float     uOpacity = 1.0;
uniform vec2      uRepeat  = vec2(1.0, 1.0);
uniform bool      uTintEnabled = false;
uniform vec3      uBaseColor   = vec3(1.0, 1.0, 1.0);
```

- [ ] **Step 2: Add the tint block after sampling**

Find:

```glsl
    vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);
```

Replace with:

```glsl
    vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);

    if (uTintEnabled) {
        float lum = dot(texColor.rgb, vec3(0.299, 0.587, 0.114));
        texColor.rgb = lum * uBaseColor;
    }
```

- [ ] **Step 3: Build (syncs shader to output dir)**

Run the build command.
Expected: `Build succeeded.` (Shaders compile at runtime, so a compile error here only surfaces when the app runs — verified in Task 6.)

- [ ] **Step 4: Commit**

```powershell
git add res/shaders/mesh_uv_frozen_opacity.fp
git commit -m "feat: grayscale x base color tint in per-layer-opacity shader"
```

---

## Task 3: TriMesh GPU state, uniforms, setter

**Files:**
- Modify: `src/Component/TriMesh.h` (struct ~line 80, setter decl ~line 52, uniform IDs ~line 148)
- Modify: `src/Component/TriMesh.cpp` (program setup ~line 550, render loop ~line 153, setter ~line 408)

- [ ] **Step 1: Add fields to `FrozenLayer` struct**

In `src/Component/TriMesh.h`, find:

```cpp
			bool   visible = true;
			float  opacity = 1.0f;
			glm::vec2 uvRepeat = { 1.0f, 1.0f };
```

Replace with:

```cpp
			bool   visible = true;
			float  opacity = 1.0f;
			glm::vec2 uvRepeat = { 1.0f, 1.0f };
			bool      tintEnabled = false;
			glm::vec3 baseColor   = { 1.0f, 1.0f, 1.0f };
```

- [ ] **Step 2: Declare the setter**

In `src/Component/TriMesh.h`, find:

```cpp
		void SetFrozenLayerOpacity(int index, float opacity);
```

Add after it:

```cpp
		void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);
```

- [ ] **Step 3: Add uniform ID members**

In `src/Component/TriMesh.h`, find:

```cpp
		GLuint frozenOpRepeatID = 0;
```

Add after it:

```cpp
		GLuint frozenOpTintEnabledID = 0;
		GLuint frozenOpBaseColorID   = 0;
```

- [ ] **Step 4: Query the uniform locations**

In `src/Component/TriMesh.cpp`, in the `programFrozenOpacity` setup, find:

```cpp
    frozenOpRepeatID     = glGetUniformLocation(programFrozenOpacity, "uRepeat");
```

Add after it:

```cpp
    frozenOpTintEnabledID = glGetUniformLocation(programFrozenOpacity, "uTintEnabled");
    frozenOpBaseColorID   = glGetUniformLocation(programFrozenOpacity, "uBaseColor");
```

- [ ] **Step 5: Upload uniforms in the Per-Layer Opacity draw loop**

In `src/Component/TriMesh.cpp`, find:

```cpp
					glUniform1f(frozenOpacityID, layer.opacity);
					glUniform2f(frozenOpRepeatID, layer.uvRepeat.x, layer.uvRepeat.y);
```

Add after it:

```cpp
					glUniform1i(frozenOpTintEnabledID, layer.tintEnabled ? 1 : 0);
					glUniform3f(frozenOpBaseColorID, layer.baseColor.x, layer.baseColor.y, layer.baseColor.z);
```

- [ ] **Step 6: Implement the setter**

In `src/Component/TriMesh.cpp`, find:

```cpp
	void TriMesh::SetFrozenLayerOpacity(int index, float opacity) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].opacity = opacity;
	}
```

Add after it:

```cpp
	void TriMesh::SetFrozenLayerTint(int index, bool enabled, glm::vec3 color) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].tintEnabled = enabled;
		frozenLayers[index].baseColor   = color;
	}
```

- [ ] **Step 7: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 8: Commit**

```powershell
git add src/Component/TriMesh.h src/Component/TriMesh.cpp
git commit -m "feat: wire tint uniforms and setter into TriMesh"
```

---

## Task 4: MainScene setter + load-restore

**Files:**
- Modify: `src/Scene/MainScene.h:94`
- Modify: `src/Scene/MainScene.cpp` (setter ~line 474, load-restore ~line 610)

- [ ] **Step 1: Declare the setter**

In `src/Scene/MainScene.h`, find:

```cpp
		void SetFrozenLayerOpacity(int index, float opacity);
```

Add after it:

```cpp
		void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);
```

- [ ] **Step 2: Implement the setter**

In `src/Scene/MainScene.cpp`, find:

```cpp
	void MainScene::SetFrozenLayerOpacity(int index, float opacity) {
		if (index < 0 || index >= (int)frozenLayerInfos.size()) return;
		frozenLayerInfos[index].opacity = opacity;
		mesh->SetFrozenLayerOpacity(index, opacity);
	}
```

Add after it:

```cpp
	void MainScene::SetFrozenLayerTint(int index, bool enabled, glm::vec3 color) {
		if (index < 0 || index >= (int)frozenLayerInfos.size()) return;
		frozenLayerInfos[index].tintEnabled = enabled;
		frozenLayerInfos[index].baseColor   = color;
		mesh->SetFrozenLayerTint(index, enabled, color);
	}
```

- [ ] **Step 3: Restore tint when loading a patch**

In `src/Scene/MainScene.cpp`, in `LoadUVPatch`, find:

```cpp
			mesh->AddFrozenLayer(layer.uvs, texID, layer.faceSet, layer.uvRepeat);
			mesh->SetFrozenLayerOpacity(mesh->GetFrozenLayerCount() - 1, layer.opacity);
```

Add after it:

```cpp
			mesh->SetFrozenLayerTint(mesh->GetFrozenLayerCount() - 1, layer.tintEnabled, layer.baseColor);
```

- [ ] **Step 4: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 5: Commit**

```powershell
git add src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: MainScene tint setter and load-restore"
```

---

## Task 5: ControlWindow UI (Layers tab)

**Files:**
- Modify: `src/Window/ControlWindow.cpp` (layer row ~lines 246-249)

- [ ] **Step 1: Add Tint checkbox + color picker below the Opacity control**

In `src/Window/ControlWindow.cpp`, inside the per-layer loop (within the `ImGui::PushID(i)` scope), find:

```cpp
						float op = layers[i].opacity;
						ImGui::SetNextItemWidth(180.0f);
						if (ImGui::DragFloat("Opacity", &op, 0.01f, 0.0f, 1.0f, "%.2f"))
							targetScene->SetFrozenLayerOpacity(i, op);
```

Add immediately after it (before `ImGui::PopID();`):

```cpp
						bool tint = layers[i].tintEnabled;
						if (ImGui::Checkbox("Tint", &tint))
							targetScene->SetFrozenLayerTint(i, tint, layers[i].baseColor);
						ImGui::SameLine();
						glm::vec3 col = layers[i].baseColor;
						ImGui::SetNextItemWidth(120.0f);
						if (ImGui::ColorEdit3("Base", &col.x, ImGuiColorEditFlags_NoInputs))
							targetScene->SetFrozenLayerTint(i, layers[i].tintEnabled, col);
```

(`layers` is the `const std::vector<UVPatchStore::LayerData>&` from `targetScene->GetFrozenLayers()` at line 144. `&col.x` works because `glm::vec3` is three contiguous floats. `glm::vec3` is visible here via the `MainScene.h` include chain.)

- [ ] **Step 2: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 3: Commit**

```powershell
git add src/Window/ControlWindow.cpp
git commit -m "feat: per-layer Tint toggle and color picker UI"
```

---

## Task 6: Manual verification (visual + persistence)

**Files:** none (runtime verification)

- [ ] **Step 1: Launch the built app**

Run the freshly built executable (Release x64), e.g.:

```powershell
& ".\build\Releasex64\cg-gui.exe"
```

If the path differs, locate `cg-gui.exe` under the build output and run it. The app must start without a shader-compile error in the console (this validates Task 2's GLSL).

- [ ] **Step 2: Create a layer and switch render mode**

In the app: Load Model → MultiSelect a face region → **+ New Texture** → Load Texture (pick any image) → Confirm. Then in the Controls panel set render mode to **Per-Layer Opacity**.

- [ ] **Step 3: Verify tint behavior**

In the Layers tab, on the new layer row:
- Tick **Tint** → the layer renders desaturated (grayscale). Expected: colors gone, grays remain.
- Click the **Base** swatch and pick a strong color → the layer takes that hue. Expected: grayscale × chosen color.
- Untick **Tint** → original texture colors return.

- [ ] **Step 4: Verify persistence round-trip**

With Tint on and a non-white base color set: **Save UV Patch** to a file → **Clear UVs** → **Load UV Patch** (same file). Expected: the layer reloads with Tint still enabled and the same base color, rendering identically in Per-Layer Opacity mode.

- [ ] **Step 5: Inspect the saved JSON**

Open the saved patch file in an editor. Expected: the layer object contains `"tint_enabled": true` and `"base_color": [r, g, b]`. A layer with tint off and white base must NOT contain these keys (default-omission, backward compatible).

- [ ] **Step 6: Verify backward compatibility**

Load an older patch file saved before this feature (e.g. `res/patches/back_patch_test`). Expected: loads without error, Tint off, white base — no visual change versus before.

---

## Self-Review (completed during authoring)

- **Spec coverage:** shader (Task 2), data model + persistence (Task 1), TriMesh (Task 3), MainScene setter + load-restore (Task 4), ControlWindow UI (Task 5), verification incl. backward-compat (Task 6) — every spec section maps to a task. ✅
- **Out-of-scope respected:** only `mesh_uv_frozen_opacity.fp` modified; other render modes and pending-layer preview untouched. ✅
- **Type consistency:** `SetFrozenLayerTint(int, bool, glm::vec3)` declared and called identically across TriMesh, MainScene, ControlWindow. Field names `tintEnabled` / `baseColor` consistent across `LayerData` and `FrozenLayer`. JSON keys `tint_enabled` / `base_color` consistent between save and load. ✅
- **Placeholders:** none — every code step contains complete code. ✅
- **Invariant from spec:** grayscale formula relies on RGBA-forced texture loading (already true in all three loaders); no shader defensive branch needed. ✅

# Texture Repeat (Tiling) — Design Spec

**Date:** 2026-05-16  
**Context:** P3 requirement — "重複次數" (repeat count) in texture UI; 40pt UI convenience rubric.

---

## Goal

Add per-layer **Repeat U / Repeat V** controls that tile the texture across the UV patch. A repeat value of 2.0 shows the texture twice in that axis. Implemented as a shader uniform applied at sample time, so stored UV coordinates remain unchanged.

---

## Shader Changes

### `res/shaders/mesh_uv.fp`

Add uniform and multiply before sample:

```glsl
uniform vec2 uRepeat;   // default (1.0, 1.0) = no repeat

// Replace: vec4 texColor = texture(texSampler, fragTexCoord);
// With:
vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);
```

### `res/shaders/mesh_uv_frozen.fp`

Same change:

```glsl
uniform vec2 uRepeat;

vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);
```

Texture sampler wrap mode must be `GL_REPEAT` (already the OpenGL default; verify it is not overridden to `GL_CLAMP_TO_EDGE` when uploading textures in `MainScene::LoadTexture`).

---

## Data Model Changes

### `UVEditInfo` (MainScene.h)

Add field:
```cpp
glm::vec2 uvRepeat = { 1.0f, 1.0f };
```

### `LayerData` (UVPatchStore.h/.cpp)

Add field:
```cpp
glm::vec2 uvRepeat = { 1.0f, 1.0f };
```

JSON serialisation: save as `"repeat_u"` / `"repeat_v"` (omit if both 1.0 for backwards compatibility; default to 1.0 on load if absent).

### `FrozenLayer` (TriMesh.h)

Add field:
```cpp
glm::vec2 uvRepeat = { 1.0f, 1.0f };
```

---

## TriMesh Rendering

When rendering the **pending UV** (`programUV`), pass current repeat from the caller:
```cpp
glUniform2f(glGetUniformLocation(programUV, "uRepeat"), repeat.x, repeat.y);
```

When rendering each **frozen layer**, pass its stored repeat:
```cpp
glUniform2f(glGetUniformLocation(programFrozen, "uRepeat"), layer.uvRepeat.x, layer.uvRepeat.y);
```

`TriMesh::Render` signature change: pending repeat can be passed as a new parameter, or `BindTexture`/`SetUseTexture` can be extended. **Preferred:** add `void SetPendingRepeat(glm::vec2 r)` to `TriMesh` (called from `ControlWindow` alongside other transform apply calls).

---

## MainScene Workflow

Wire `uvRepeat` through the same paths as `uvScale` / `uvTranslation`:

| Method | Change |
|--------|--------|
| `ConfirmUV(info)` | Copy `info.uvRepeat` → new `LayerData.uvRepeat`; pass to `TriMesh::AddFrozenLayer` |
| `ReEditLayer(i)` | Read `frozenLayerInfos[i].uvRepeat` → returned `UVEditInfo.uvRepeat` |
| `UpdateFrozenLayer(i, info)` | Write `info.uvRepeat` → `frozenLayerInfos[i].uvRepeat`; re-upload via `TriMesh::UpdateFrozenLayer` |

---

## ControlWindow UI

In the **Transform section** of the Texture Workflow window, add below Scale:

```
Repeat U  [DragFloat, range 0.1–20, step 0.1]
Repeat V  [DragFloat, range 0.1–20, step 0.1]
```

Changes call `mainScene_->mesh->SetPendingRepeat({repeatU, repeatV})` immediately (same pattern as translate/scale — no need to go through `ApplyUVTransform` since repeat is a shader uniform, not a vertex transform).

`Reset Transform` button also resets Repeat U/V to 1.0.

---

## Files Changed

| File | Change |
|------|--------|
| `res/shaders/mesh_uv.fp` | Add `uRepeat` uniform |
| `res/shaders/mesh_uv_frozen.fp` | Add `uRepeat` uniform |
| `src/Component/TriMesh.h/.cpp` | Add `FrozenLayer.uvRepeat`, `SetPendingRepeat()`, pass uniform in Render |
| `src/Scene/MainScene.h` | Add `uvRepeat` to `UVEditInfo` |
| `src/Scene/MainScene.cpp` | Wire through `ConfirmUV`, `ReEditLayer`, `UpdateFrozenLayer` |
| `src/Component/UVPatchStore.h/.cpp` | Add `LayerData.uvRepeat`, serialise/deserialise |
| `src/Window/ControlWindow.h/.cpp` | Add Repeat U/V sliders, reset in Reset Transform |

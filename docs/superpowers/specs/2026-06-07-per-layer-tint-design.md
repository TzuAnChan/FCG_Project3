# Per-Layer Grayscale × Base Color (Tint) — Design Spec

**Date:** 2026-06-07
**Context:** Add a per-layer "material tint" entry point in the Layers UI — convert a layer's
texture to grayscale and multiply by a chosen base color (Gemini "Plan A": single grayscale
texture × `uBaseColor`). Lets a plain black/white texture read as a colored material without
normal maps or multi-texture setups.

---

## Goal

Each confirmed layer gains two settings: a **Tint toggle** and a **Base Color**. When the
toggle is on, the fragment shader converts the sampled texture to luminance and multiplies it
by the base color before lighting.

**Scope (this iteration):** effective in **Per-Layer Opacity** render mode only. The other
three modes (Opaque / Blend / Two-Pass Blend) are out of scope and left unchanged.

Grayscale uses standard Rec.601 luminance:

```glsl
float lum = dot(texColor.rgb, vec3(0.299, 0.587, 0.114));
texColor.rgb = lum * uBaseColor;   // then proceed through existing lighting
```

Base color defaults to white `(1,1,1)`: enabling tint with white = pure desaturation
(grayscale); adjusting the color tints the layer.

---

## Out of Scope (YAGNI)

- Tint in the other 3 render modes (`mesh_uv_frozen.fp`, `mesh_uv_accum.fp`) — future extension.
- Live preview on the editing/pending layer in the Texture Workflow window — confirmed layers only.
- Normal maps / multi-texture material setup (Gemini "Plan B").
- Note (parked, not in scope): in Blend / Per-Layer Opacity modes the fragment alpha is
  `diff * texColor.a * uOpacity`, so the diffuse term `diff` makes layers leak the base mesh
  in shadowed areas even at opacity 1. Diagnosed only — not fixed here.

---

## Changes

The data flow mirrors the existing per-layer **opacity** path exactly (5 touch points).

### 1. Shader — `res/shaders/mesh_uv_frozen_opacity.fp`

Add two uniforms and apply tint right after sampling, before the lighting block:

```glsl
uniform bool uTintEnabled = false;
uniform vec3 uBaseColor   = vec3(1.0, 1.0, 1.0);

// after: vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);
if (uTintEnabled) {
    float lum = dot(texColor.rgb, vec3(0.299, 0.587, 0.114));
    texColor.rgb = lum * uBaseColor;
}
```

No other shader is modified.

**Invariant relied upon:** all texture loaders force 4 channels — `stbi_load(..., 4)` with
`GL_RGBA` upload (`MainScene.cpp:531`, `:397`, `:598`). This expands single-channel grayscale
images to `R=G=B`, so the Rec.601 `lum` equals the original gray value (no darkening). The clean
formula above depends on this; the defensive `R==G==B` branch is therefore unnecessary. Do not
change the loaders to upload native `GL_RED`/`GL_RGB` without revisiting this.

### 2. `UVPatchStore::LayerData` — data model + persistence (`src/Component/UVPatchStore.{h,cpp}`)

- Add fields:
  ```cpp
  bool      tintEnabled = false;
  glm::vec3 baseColor   = {1.0f, 1.0f, 1.0f};
  ```
- `SaveLayers`: mirror the opacity pattern — write only when non-default
  (`tintEnabled` true, or `baseColor != (1,1,1)`). `baseColor` serializes as a 3-element array.
- `LoadLayers`: read with defaults (`tintEnabled=false`, `baseColor=(1,1,1)`), so older patch
  files load unchanged (backward compatible).

### 3. `TriMesh` (`src/Component/TriMesh.{h,cpp}`)

- `FrozenLayer` struct: add `bool tintEnabled = false; glm::vec3 baseColor = {1,1,1};`.
- New uniform locations queried in the `programFrozenOpacity` setup:
  `frozenOpTintEnabledID`, `frozenOpBaseColorID`.
- In the `PerLayerOpacity` draw loop, upload per layer:
  `glUniform1i(frozenOpTintEnabledID, layer.tintEnabled ? 1 : 0);`
  `glUniform3f(frozenOpBaseColorID, layer.baseColor.x, .y, .z);`
- New setter `void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);`
  (sets `frozenLayers[index]` fields).
- `AddFrozenLayer` path: new layers carry the struct defaults (false / white).

### 4. `MainScene` (`src/Scene/MainScene.{h,cpp}`)

- `void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);` — bounds-check, update
  `frozenLayerInfos[index].tintEnabled`/`.baseColor`, forward to `mesh->SetFrozenLayerTint(...)`.
  (Direct mirror of `SetFrozenLayerOpacity`.)
- Load-restore path (near `MainScene.cpp:610`, where opacity is re-pushed after
  `AddFrozenLayer`): also push the loaded `tintEnabled` / `baseColor` to the mesh.
- `frozenLayerInfos` is the same `std::vector<UVPatchStore::LayerData>` returned by
  `GetFrozenLayers()`, so the new fields surface to the UI automatically, and `MoveFrozenLayer`
  reorders them along with the layer.

### 5. `ControlWindow` — UI (`src/Window/ControlWindow.cpp`, layer row ~line 246)

Below the existing `Opacity` `DragFloat`, in each layer row:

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

(Inside the existing `ImGui::PushID(i)` scope.)

---

## Verification

1. Load a model, build a MultiSelect region, create a layer with a (ideally grayscale-ish) texture.
2. Switch render mode to **Per-Layer Opacity**.
3. Tick **Tint** → the layer renders desaturated (grayscale). Adjust **Base** color → the layer
   takes that hue.
4. Untick **Tint** → returns to the original texture colors.
5. **Save UV Patch**, **Clear UVs**, **Load UV Patch** → tint toggle and base color are restored.
6. Load an older patch file (no tint fields) → loads with tint off, white base (no crash, no change).

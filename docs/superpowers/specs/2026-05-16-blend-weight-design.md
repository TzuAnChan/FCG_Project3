# Per-Layer Opacity — Design Spec

**Date:** 2026-05-16 (revised 2026-06-05)
**Context:** P3 requirement — "混合比例" (blend ratio) in texture UI; 40pt UI convenience rubric.

> **Revision note (2026-06-05):** The original spec proposed a per-layer *blend weight* (0.0–2.0) that multiplied each layer's **RGB** and was active in all three render modes. During implementation this was changed to the design below: a single new **Per-Layer Opacity** render mode that scales each layer's **alpha** (0.0–1.0). The existing three modes are left untouched. This file now documents what shipped (commit `feat: add Per-Layer Opacity render mode`).

---

## Current Behaviour

Frozen layers render in one of three modes, none of which has any per-layer weighting:

- **Opaque** / **Blend** — single pass via `programFrozen` (`mesh_uv_frozen.fp`). Blend uses `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA` with `alpha = diff * texColor.a`; Opaque forces `alpha = 1`.
- **TwoPassBlend** — order-independent count → accum → composite, additive accumulate then normalise by overlap count.

---

## Goal

Add a **4th render mode, "Per-Layer Opacity"**, that renders like **Blend** (single-pass alpha-over) but scales each frozen layer's contribution by a per-layer **opacity** slider (range 0.0–1.0, default 1.0). Opacity is *不透明度*: 1.0 = fully opaque, 0.0 = fully transparent.

**The existing Opaque / Blend / Two-Pass Blend modes are not modified** — the weighting lives only in the new mode.

---

## Why alpha-over (not additive)

The new mode uses `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)` (Porter-Duff "over"): `out = src.rgb*α + dst.rgb*(1−α)`. This is what *opacity* means — a layer occludes what is behind it in proportion to its alpha. Additive (`GL_ONE, GL_ONE`) only adds colour (glow), can never occlude, and would not express transparency. The trade-off is that alpha-over is order-dependent (ideal draw order is back-to-front); that is inherent to opacity compositing and acceptable here.

---

## Shader Change

### New file: `res/shaders/mesh_uv_frozen_opacity.fp`

A copy of `mesh_uv_frozen.fp` that always blends and scales alpha by a per-layer uniform. No existing shader is edited.

```glsl
uniform float uOpacity = 1.0;   // per-layer opacity, 0..1
// ... same lit RGB as mesh_uv_frozen.fp ...
vFragColor.rgb = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
vFragColor.a   = diff * texColor.a * uOpacity;   // alpha scaled by opacity
```

The `= 1.0` initializer (valid in GLSL 4.30) is a safe default; C++ sets it per layer every frame.

---

## Data Model Changes

### `FrozenLayer` (TriMesh.h)

```cpp
float opacity = 1.0f;
```

### `LayerData` (UVPatchStore.h/.cpp)

```cpp
float opacity = 1.0f;
```

JSON: saved as `"opacity"` (omitted when 1.0; defaults to 1.0 on load if absent), in both the multi-layer and legacy single-patch load branches.

### `UVEditInfo` (MainScene.h)

**No change.** Opacity is a property of a confirmed frozen layer, not of an edit session. Re-editing a layer preserves its opacity (`UpdateFrozenLayer` rewrites the UV/transform/texture fields individually and never touches `opacity`).

---

## TriMesh Rendering

A new program `programFrozenOpacity` (vertex `mesh_uv_frozen.vp` + fragment `mesh_uv_frozen_opacity.fp`) is built in `CreateBuffers`, with cached uniforms `frozenOpMatVPID`, `frozenOpModelID`, `frozenOpTexSamplerID`, `frozenOpacityID`.

`TriMesh::Render` handles `RenderMode::PerLayerOpacity` as a dedicated `else if` branch beside the Opaque/Blend path (the Two-Pass branch is unchanged):

```cpp
} else if (mode == RenderMode::PerLayerOpacity) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthFunc(GL_LEQUAL);
    glUseProgram(programFrozenOpacity);
    glUniformMatrix4fv(frozenOpModelID, 1, GL_FALSE, &model[0][0]);
    for (auto& layer : frozenLayers) {
        if (!layer.visible) continue;
        glUniform1f(frozenOpacityID, layer.opacity);
        // bind vao + texture, draw
    }
    glDisable(GL_BLEND);
    glDepthFunc(GL_LESS);
}
```

`TriMesh` adds: `void SetFrozenLayerOpacity(int index, float opacity)` (bounds-checked).

---

## MainScene Workflow

```cpp
void SetFrozenLayerOpacity(int index, float opacity);
// frozenLayerInfos[index].opacity = opacity; mesh->SetFrozenLayerOpacity(index, opacity);
```

| Method | Change |
|--------|--------|
| `ConfirmUV(info)` | New `LayerData.opacity = 1.0f` (default) |
| `ReEditLayer(i)` | No change (opacity not in `UVEditInfo`) |
| `UpdateFrozenLayer(i, info)` | No change — `opacity` preserved |
| `LoadUVPatch` | After `AddFrozenLayer`, `SetFrozenLayerOpacity(GetFrozenLayerCount()-1, layer.opacity)` |
| `SaveUVPatch` / `LoadUVPatch` | Serialise via `UVPatchStore` |

---

## ControlWindow UI

**Render Mode** radio gains a 4th option `Per-Layer Opacity` (rm=3) → `SetRenderMode(RenderMode::PerLayerOpacity)`.

In **Page 1 — Layers**, each layer row gains an opacity slider below the row:

```
[==]  texture_name.png   [Delete]
      Opacity: [====o    ] 1.00    ← DragFloat, range 0.0–1.0, step 0.01
```

On change: `mainScene_->SetFrozenLayerOpacity(layerIndex, newOpacity)`. Always visible; the value persists across mode switches but only affects rendering in Per-Layer Opacity mode.

---

## Files Changed

| File | Change |
|------|--------|
| `res/shaders/mesh_uv_frozen_opacity.fp` | **New** — frozen shader + `uOpacity` alpha multiply |
| `src/Component/TriMesh.h/.cpp` | `RenderMode::PerLayerOpacity`; `FrozenLayer.opacity`; `programFrozenOpacity` + uniforms; new `Render` branch; `SetFrozenLayerOpacity` |
| `src/Scene/MainScene.h/.cpp` | `SetFrozenLayerOpacity`; default in `ConfirmUV`; restore in `LoadUVPatch` |
| `src/Component/UVPatchStore.h/.cpp` | `LayerData.opacity`; `"opacity"` serialise/deserialise |
| `src/Window/ControlWindow.cpp` | Per-Layer Opacity radio; per-layer Opacity slider |

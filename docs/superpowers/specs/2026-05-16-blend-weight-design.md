# Per-Layer Blend Weight — Design Spec

**Date:** 2026-05-16  
**Context:** P3 requirement — "混合比例" (blend ratio) in texture UI; 40pt UI convenience rubric.

---

## Current Behaviour

TwoPassBlend accumulates layer colors additively (GL_ONE, GL_ONE). The composite shader discards pixels where count=0 and outputs the raw accum sum for covered pixels. Blend mode does the same. **No per-layer weight exists.**

---

## Goal

Add a per-layer **Blend Weight** slider (range 0.0–2.0, default 1.0) that scales each frozen layer's contribution to the final composite. Works in all three render modes (Opaque, Blend, TwoPassBlend).

---

## Shader Change

### `res/shaders/mesh_uv_frozen.fp`

Add uniform and multiply final color:

```glsl
uniform float uLayerWeight;  // default 1.0

// At end of main(), before any output, add:
vFragColor.rgb *= uLayerWeight;
// (alpha unchanged — preserves existing blend-mode alpha behaviour)
```

---

## Data Model Changes

### `FrozenLayer` (TriMesh.h)

Add field:
```cpp
float blendWeight = 1.0f;
```

### `LayerData` (UVPatchStore.h/.cpp)

Add field:
```cpp
float blendWeight = 1.0f;
```

JSON: save as `"blend_weight"` (omit if 1.0; default to 1.0 on load if absent).

### `UVEditInfo` (MainScene.h)

**No change.** Blend weight is a property of a confirmed frozen layer, not of an edit session. When re-editing a layer, weight is preserved in `LayerData` and written back unchanged by `UpdateFrozenLayer`.

---

## TriMesh Rendering

In `TriMesh::Render`, when rendering each frozen layer, pass its weight:

```cpp
glUniform1f(glGetUniformLocation(programFrozen, "uLayerWeight"), layer.blendWeight);
```

This applies in all render modes (Opaque, Blend, TwoPassBlend) since all three use `programFrozen` for frozen layers.

---

## MainScene Workflow

Add method to update a single layer's weight without triggering a full re-edit:

```cpp
void SetFrozenLayerBlendWeight(int index, float weight);
```

Implementation: `frozenLayerInfos[index].blendWeight = weight; mesh->SetFrozenLayerBlendWeight(index, weight);`

`TriMesh` adds: `void SetFrozenLayerBlendWeight(int index, float weight) { frozenLayers[index].blendWeight = weight; }`

Wire through existing paths:
| Method | Change |
|--------|--------|
| `ConfirmUV(info)` | New `LayerData.blendWeight = 1.0f` (default) |
| `ReEditLayer(i)` | No change (weight not in `UVEditInfo`) |
| `UpdateFrozenLayer(i, info)` | Preserve existing `frozenLayerInfos[i].blendWeight` (do not overwrite) |
| `SaveUVPatch` / `LoadUVPatch` | Serialise via `UVPatchStore` |

---

## ControlWindow UI

In **Page 1 — Layers**, each layer row gains a weight slider rendered below the layer name:

```
[==]  texture_name.png   [Delete]
      Weight: [====o    ] 1.00    ← DragFloat, range 0.0–2.0, step 0.01
```

On slider change: call `mainScene_->SetFrozenLayerBlendWeight(layerIndex, newWeight)`.

The slider is always visible (not only during re-edit) so users can live-adjust weights while viewing the 3D result.

---

## Files Changed

| File | Change |
|------|--------|
| `res/shaders/mesh_uv_frozen.fp` | Add `uLayerWeight` uniform, multiply rgb output |
| `src/Component/TriMesh.h/.cpp` | Add `FrozenLayer.blendWeight`, pass uniform in Render, add `SetFrozenLayerBlendWeight` |
| `src/Scene/MainScene.h/.cpp` | Add `SetFrozenLayerBlendWeight()`; wire through ConfirmUV |
| `src/Component/UVPatchStore.h/.cpp` | Add `LayerData.blendWeight`, serialise/deserialise |
| `src/Window/ControlWindow.cpp` | Add weight slider in Layers page |

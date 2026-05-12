# UV Mesh Transform Controls — Design Spec

**Date:** 2026-05-12
**Goal:** Add rotation, translation, scale, and horizontal/vertical flip controls to the Texture Workflow UV canvas, so users can quickly align the 2D UV layout to match the 3D mesh orientation without manual vertex-by-vertex adjustments.

---

## Decisions

| Question | Decision |
|----------|----------|
| Transform model | Absolute from base — fields show total offset from parameterized position |
| Pivot point | UV mesh centroid (average of all valid base UV vertices) |
| Apply timing | Immediate — UV data updates in real-time as fields are dragged |
| UI layout | Section between canvas and weight radio buttons (Layout A) |
| Persistence | Stored in `FrozenLayer` alongside `baseUVs` snapshot |

---

## Architecture

### Files Changed

| File | Change |
|------|--------|
| `src/Scene/MainScene.h` | Extend `FrozenLayer` with `UVTransformState`; update `ConfirmUV`, `UpdateFrozenLayer`, `ReEditLayer` signatures |
| `src/Scene/MainScene.cpp` | Implement updated functions |
| `src/Window/ControlWindow.h` | Add `UVTransformState` fields + `baseUVs` snapshot |
| `src/Window/ControlWindow.cpp` | UI controls, `ApplyUVTransform()` helper, snapshot + lifecycle logic |

---

## Data Structures

### `UVTransformState` (new, in `MainScene.h`)

```cpp
struct UVTransformState {
    std::unordered_map<int, glm::vec2> baseUVs;   // pre-transform UV snapshot
    float     rotationDeg = 0.0f;
    glm::vec2 translation = {0.0f, 0.0f};
    float     scale       = 1.0f;
    bool      flipH       = false;
    bool      flipV       = false;
};
```

Stored inside each `FrozenLayer`. `baseUVs` holds the UV positions at parameterization time (before any transform). The final rendered UV = `ApplyTransform(baseUVs, params)`.

### New `ControlWindow.h` fields

```cpp
UVTransformState uvTransform;   // current editing transform state
// baseUVs lives inside uvTransform.baseUVs
```

---

## Transform Pipeline

Applied in `ApplyUVTransform()` (private helper in ControlWindow):

```
centroid = average of uvTransform.baseUVs (valid vertices: x >= 0)

for each (idx, baseUV) in uvTransform.baseUVs where baseUV.x >= 0:
    p = baseUV - centroid
    if flipH: p.x = -p.x
    if flipV: p.y = -p.y
    p = rotate2D(p, rotationDeg)
    p = p * scale
    p += centroid
    p += translation
    MoveUVVertex(idx, p)
```

Rotation direction: positive = counter-clockwise (standard math convention).

---

## MainScene API Changes

```cpp
// ConfirmUV — saves new frozen layer with transform state
void ConfirmUV(const UVTransformState& ts);

// UpdateFrozenLayer — replaces existing layer's transform state
void UpdateFrozenLayer(int idx, const UVTransformState& ts);

// ReEditLayer — loads baseUVs into pending UV map, returns saved transform state
UVTransformState ReEditLayer(int i);
```

`ReEditLayer` sets the pending UV map to `baseUVs` (pre-transform), not the final UV. ControlWindow receives the returned `UVTransformState` and restores UI fields + calls `ApplyUVTransform()` immediately.

**Backward compatibility:** Layers saved before this feature have empty `baseUVs`. In this case, `ReEditLayer` loads the final UV positions as usual (existing behavior) and returns a neutral `UVTransformState`. ControlWindow takes a fresh snapshot of those loaded UVs as the new `baseUVs` and resets transform fields to neutral.

---

## Lifecycle

| 時機 | 動作 |
|------|------|
| `+ New Texture` | 呼叫 `Parameterize()` 後立即拍快照（從 scene 取得參數化結果存入 `baseUVs`），重置 transform 欄位 |
| `Load Texture` 成功 | 拍快照，重置 transform 欄位 |
| `doReEdit` | 呼叫 `ReEditLayer(i)` 取得 `UVTransformState`，載入 `baseUVs`（快照），還原 transform 欄位，立即套用 |
| 切換 Weight（re-parameterize） | 拍新快照（scene re-parameterize 後），保留 transform 欄位，呼叫 `ApplyUVTransform()` |
| `Confirm`（新 layer） | 呼叫 `ConfirmUV(uvTransform)`，清除 ControlWindow 快照，重置欄位 |
| `Replace Layer` | 呼叫 `UpdateFrozenLayer(idx, uvTransform)`，清除快照，重置欄位 |
| `Add as New` | 呼叫 `ConfirmUV(uvTransform)`，清除快照，重置欄位 |
| `Discard` | 清除快照，重置欄位（不儲存） |
| Reset 按鈕 | 重置 transform 欄位（rotation=0, translation=0, scale=1, flipH/V=false），`baseUVs` 不動，呼叫 `ApplyUVTransform()` |

---

## Custom Mode Vertex Drag

Dragging in Custom mode modifies a vertex in "final UV space." To keep `baseUVs` consistent:

```
mouseUV = screen_to_uv(mousePos)   // with zoom/pan
baseUV  = inverse_transform(mouseUV, uvTransform)
uvTransform.baseUVs[draggingVertIdx] = baseUV
ApplyUVTransform()                 // re-apply to all vertices
```

Inverse transform (reverse of pipeline):
```
p = mouseUV - translation
p -= centroid
p = p / scale
p = rotate2D(p, -rotationDeg)
if flipH: p.x = -p.x
if flipV: p.y = -p.y
p += centroid
```

---

## UI

Inserted between the UV canvas and the weight radio buttons, separated by `ImGui::Separator()`:

```
──────────────────────────────────
Transform
Rotation (deg)  [DragFloat  speed=0.5 ]
Trans X         [DragFloat  speed=0.001]   Y [DragFloat  speed=0.001]
Scale           [DragFloat  speed=0.01, clamp 0.01–10.0]
[↔ Flip H]  [↕ Flip V]  [Reset]
──────────────────────────────────
○ MeanValue  ○ Uniform  ○ Cotangent  ○ Custom
```

All `DragFloat` changes call `ApplyUVTransform()` immediately on value change.  
Flip H / Flip V toggle their bool and call `ApplyUVTransform()`.  
Reset sets all fields to neutral and calls `ApplyUVTransform()`.

The Transform section is only shown when `pendingTexID != 0` (same condition as weight/confirm row).

---

## Out of Scope

- Non-uniform scale (X/Y independent) — not requested
- Pan support for moving the canvas view (separate from UV translation)
- Undo/redo system

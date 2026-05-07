# Frozen Layer V2 Design

**Date:** 2026-05-07  
**Status:** Approved

---

## Overview

Three features added to the frozen layer system:

1. **Re-edit** — click a frozen layer to open it as a new pending layer for editing
2. **Render Modes** — global toggle between Opaque and Blend rendering
3. **Drag to Reorder** — drag frozen layers to change their index in the UI

---

## 1. Data Model Changes

### `LayerData` (UVPatchStore.h)

Add `faceSet` field:

```cpp
struct LayerData {
    std::unordered_map<int, glm::vec2> uvs;
    std::string texturePath;
    std::unordered_set<int> faceSet;  // selected faces when UV was computed
};
```

`faceSet` is populated in `ConfirmUV()` from `selector->GetSelectedFaces()`.  
`faceSet` is serialised to JSON alongside `uvs` and `texturePath`.

### `TriMesh::FrozenLayer` (TriMesh.h)

Add `visible` flag:

```cpp
struct FrozenLayer {
    GLuint vao;
    GLuint uvVBO;
    GLuint texID;
    bool visible = true;
};
```

Skipped during render when `visible = false`.  
New method: `SetFrozenLayerVisible(int index, bool visible)`.  
New method: `MoveFrozenLayer(int from, int to)` — swaps the full struct (VAO/VBO/texID/visible).  
New method: `UpdateFrozenLayer(int index, const uvMap&, GLuint texID)` — re-uploads GPU buffer for layer i.

### `MainScene` (MainScene.h)

Add:

```cpp
int pendingSourceIndex = -1;  // -1 = new layer, >= 0 = re-editing from layer i
RenderMode renderMode = RenderMode::Opaque;
```

`RenderMode` enum:

```cpp
enum class RenderMode { Opaque, Blend };
```

New methods:
- `ReEditLayer(int i)` — copies layer i data into pending state, hides layer i
- `UpdateFrozenLayer(int i, ...)` — updates GPU buffer and `frozenLayerInfos[i]` in place
- `MoveFrozenLayer(int from, int to)` — reorders both `frozenLayerInfos` and `mesh->MoveFrozenLayer`

### `ControlWindow` (ControlWindow.h)

Add:

```cpp
int pendingSourceIndex = -1;  // mirrors MainScene value, drives Confirm modal variant
```

---

## 2. Unified Layer List (UI)

The Layers page shows all confirmed frozen layers plus, if a pending layer exists, a highlighted row at the bottom.

```
≡  Layer 0 - texture_a.png    [Delete]
≡  Layer 1 - texture_b.png    [Delete]
   [PENDING] editing...        (highlighted, no ≡, no Delete)
```

- `≡` handle: drag-drop source/target (confirmed layers only)
- Row text click: triggers Re-edit (see §4)
- Pending row: fixed at bottom, not draggable, no Delete

---

## 3. Rendering Logic

`TriMesh::Render()` signature updated:

```cpp
void Render(const glm::mat4 proj, const glm::mat4 view, RenderMode mode);
```

`RenderMode` is owned by `MainScene` and passed in each frame.

### Opaque Mode

- Draw frozen layers index 0 → n-1 in order; higher index renders on top (overwrites).
- Layers with `visible = false` are skipped.
- Frozen shader keeps `vFragColor.a = 1.0`.

### Blend Mode

- Enable `GL_BLEND` with `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA` before drawing frozen layers.
- Layers with `visible = false` are skipped.
- Frozen shader outputs the texture's native alpha channel. A `uniform bool uBlendMode` controls this — same shader file, no duplication.
- Draw order is still index 0 → n-1; higher index blends on top.
- Disable `GL_BLEND` after frozen layers are drawn.

### Render Mode Toggle (UI)

Placed in the Controls page, below the UV Patches section:

```
Render Mode:  ( ) Opaque   ( ) Blend
```

---

## 4. Drag to Reorder

Implemented with ImGui drag-drop on the Layers list.

- Each confirmed layer row has a `≡` handle on the left (`BeginDragDropSource` / `BeginDragDropTarget`).
- Pending layer has no handle and is not a drop target.
- On drop: call `MainScene::MoveFrozenLayer(from, to)`.
  - Reorders `frozenLayerInfos` vector.
  - Calls `mesh->MoveFrozenLayer(from, to)` to reorder GPU structs.
- If a re-edit is active (`pendingSourceIndex >= 0`) and the move affects that index, update `pendingSourceIndex` accordingly.

---

## 5. Re-edit Flow

### Trigger

Clicking the row text of a confirmed layer.

**If a pending layer already exists** (workflow window open):
- Show existing Discard modal first.
- If user discards: close workflow, restore visibility of any previously hidden layer, then proceed with re-edit.
- If user cancels: abort re-edit, keep current pending state.

### `MainScene::ReEditLayer(int i)`

1. Copy `frozenLayerInfos[i].uvs` → `pendingUV.uvs`
2. Copy `frozenLayerInfos[i].texturePath` → `currentTexturePath`; reload texture into `mesh->BindTexture()`
3. Restore multiselect from `frozenLayerInfos[i].faceSet` via `selector->ClearMultiSelect()` then re-insert faces
4. `mesh->SetFrozenLayerVisible(i, false)`
5. `mesh->UpdateUVBuffer(pendingUV.uvs)` and `mesh->SetUseTexture(true)`

`ControlWindow` sets `pendingSourceIndex = i` and opens workflow window.

### Confirm (Re-edit)

When `pendingSourceIndex >= 0`, Confirm button shows a modal:

```
Apply changes to Layer i, or add as a new layer?
[Replace Layer i]   [Add as New]   [Cancel]
```

- **Replace Layer i**: call `MainScene::UpdateFrozenLayer(i)` — reads current `pendingUV.uvs`, `currentTexturePath`, `selector->GetSelectedFaces()` to update `frozenLayerInfos[i]`, re-uploads GPU buffer, sets `visible = true`. Then clear all pending state.
- **Add as New**: restore `mesh->SetFrozenLayerVisible(i, true)`, then call normal `ConfirmUV()` to append to end.
- **Cancel**: close modal, return to workflow. Pending state unchanged.

### Confirm (New Layer, `pendingSourceIndex == -1`)

No modal. Calls existing `ConfirmUV()` directly.

### Discard (Re-edit)

Existing Discard modal. On confirm:
- If `pendingSourceIndex >= 0`: call `mesh->SetFrozenLayerVisible(pendingSourceIndex, true)`
- Reset `pendingSourceIndex = -1`
- Clear all pending state (existing `DiscardPendingUV()` logic)

---

## 6. JSON Serialisation

`faceSet` added to the JSON layer format:

```json
{
  "layers": [
    {
      "texture_path": "...",
      "face_set": [3, 7, 12, 15],
      "patch": [{"vertex_idx": 42, "u": 0.31, "v": 0.72}]
    }
  ]
}
```

Backward compatible: if `face_set` key is absent on load, `faceSet` defaults to empty (re-edit will restore an empty multiselect).

---

## Components Touched

| Component | Change |
|-----------|--------|
| `UVPatchStore` | `LayerData` gains `faceSet`; JSON serialisation updated |
| `TriMesh` | `FrozenLayer` gains `visible`; new `SetFrozenLayerVisible`, `MoveFrozenLayer`, `UpdateFrozenLayer` methods; `Render()` takes `RenderMode`; Blend mode changes frozen shader usage |
| `MainScene` | `RenderMode` enum + field; `pendingSourceIndex`; `pendingFaceSet`; new `ReEditLayer`, `UpdateFrozenLayer`, `MoveFrozenLayer` methods; `ConfirmUV` stores `faceSet` |
| `ControlWindow` | Layers list shows pending row; `≡` drag handles; row-click triggers re-edit; Confirm modal variant for re-edit; Render Mode radio buttons |
| `mesh_uv_frozen.fp` | Add `uniform bool uBlendMode`; output texture alpha when true, force `a = 1.0` when false |

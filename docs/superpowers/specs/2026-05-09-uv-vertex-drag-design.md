# UV Vertex Drag — Design Spec

**Date:** 2026-05-09  
**Feature:** Interactive UV vertex dragging in the Texture Workflow canvas

---

## Overview

After parameterization, the user can drag any UV vertex (boundary or interior) in the Texture Workflow canvas to manually adjust UV coordinates. The 3D viewport updates in real time as the vertex is dragged.

---

## Scope

| In scope | Out of scope |
|----------|-------------|
| Drag any UV vertex in the pending UV canvas | Undo / redo |
| Real-time 3D buffer update while dragging | Dragging frozen layer UVs |
| Clamp UV to [0,1] | Seam insertion, BVH acceleration |

---

## Architecture

```
ControlWindow                        MainScene
─────────────────────                ─────────────────────────────────
drag state:                          MoveUVVertex(vertIdx, newUV)
  hoveredVertIdx = -1      ───────►    pendingUV.uvs[vertIdx] = newUV
  draggingVertIdx = -1                 mesh->UpdateUVBuffer(
                                         pendingUV.uvs,
                                         selector->GetSelectedFaces()
                                       )
```

Only two changes to the codebase:
- `ControlWindow`: new state fields + canvas interaction logic
- `MainScene`: one new method `MoveUVVertex`

`TriMesh`, `UVMapper`, `Selector` are untouched.

---

## MainScene

### New method

```cpp
// MainScene.h
void MoveUVVertex(int vertIdx, glm::vec2 newUV);

// MainScene.cpp
void MainScene::MoveUVVertex(int vertIdx, glm::vec2 newUV) {
    pendingUV.uvs[vertIdx] = newUV;
    mesh->UpdateUVBuffer(pendingUV.uvs, selector->GetSelectedFaces());
}
```

`GetSelectedFaces()` is safe to read here: if the user adds a face to the selection during the workflow, they must change a weight radio button to re-parameterize, which replaces `pendingUV` with a freshly computed result using the new face set. Dragging and clicking a radio button cannot happen simultaneously.

---

## ControlWindow

### New state fields

```cpp
int hoveredVertIdx  = -1;
int draggingVertIdx = -1;
```

Both reset to `-1` whenever the workflow closes or is discarded.

### Canvas interaction

Replace `ImGui::Dummy(ImVec2(size, size))` with:

```cpp
ImGui::InvisibleButton("uv_canvas", ImVec2(size, size));
```

This makes the canvas region capture mouse input. The `ImDrawList` texture/wireframe draws that precede it are unaffected.

### Per-frame logic (only when `pendingTexID != 0`)

**1. Hover detection** — when canvas is hovered and no drag is active:

Iterate all entries in `pendingUV.uvs`. For each vertex, compute its screen position:
```
screen.x = canvasPos.x + uv.x * size
screen.y = canvasPos.y + (1 - uv.y) * size
```
Find the closest vertex to `ImGui::GetMousePos()`. If the distance is ≤ 8px, set `hoveredVertIdx`; otherwise set to `-1`.

**2. Start drag** — `IsItemHovered() && IsMouseClicked(ImGuiMouseButton_Left) && hoveredVertIdx != -1`:
```cpp
draggingVertIdx = hoveredVertIdx;
```

**3. Drag in progress** — `IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1`:
```cpp
ImVec2 mouse = ImGui::GetMousePos();
glm::vec2 newUV = {
    std::clamp((mouse.x - canvasPos.x) / size, 0.0f, 1.0f),
    std::clamp(1.0f - (mouse.y - canvasPos.y) / size, 0.0f, 1.0f)
};
targetScene->MoveUVVertex(draggingVertIdx, newUV);
```

**4. End drag** — `IsMouseReleased(ImGuiMouseButton_Left)`:
```cpp
draggingVertIdx = -1;
```

### Visual feedback (ImDrawList, drawn after wireframe)

| State | Style |
|-------|-------|
| Hovered vertex | `AddCircle`, white, radius 6px, thickness 1.5px |
| Dragging vertex | `AddCircleFilled`, orange `IM_COL32(255,140,0,255)`, radius 6px |

Both drawn on top of the UV wireframe.

### State reset

Add to the Discard path and workflow-close path:
```cpp
hoveredVertIdx  = -1;
draggingVertIdx = -1;
```

---

## Data flow summary

```
User drags vertex in canvas
  → ControlWindow computes new UV (clamped)
  → MainScene::MoveUVVertex(vertIdx, newUV)
      → pendingUV.uvs[vertIdx] = newUV
      → mesh->UpdateUVBuffer(pendingUV.uvs, faceSet)
          → GPU VBO updated
  → 3D viewport reflects new UV on next render
```

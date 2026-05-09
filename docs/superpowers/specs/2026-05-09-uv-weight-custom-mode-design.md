# UV Weight Modes & Custom Drag — Design Spec

**Date:** 2026-05-09  
**Feature:** Custom weight mode, boundary-only drag with auto interior resolve, MeanValue as default

---

## Overview

The UV workflow gains a "Custom" weight mode and smarter drag behaviour:

- **Uniform / Cotangent / MeanValue modes**: only boundary vertices are draggable; dragging one auto-resolves all interior vertices each frame.
- **Custom mode**: all vertices (boundary + interior) are freely draggable; no auto-compute.
- **Default weight**: MeanValue (index 0, first in UI).
- **Weight enum reordered**: MeanValue = 0, Uniform = 1, Cotangent = 2.

---

## Drag Behaviour Matrix

| Mode | Drag boundary | Drag interior |
|------|--------------|--------------|
| MeanValue / Uniform / Cotangent | Allowed — each frame calls `ResolveInteriorWithCurrentBoundary(weight)` | Blocked (vertex not hoverable) |
| Custom | Allowed — calls `MoveUVVertex` only | Allowed — calls `MoveUVVertex` only |

---

## Weight Switching Rules

| From → To | Action |
|-----------|--------|
| any → Custom (3) | No recompute; mode switches, positions unchanged |
| Custom (3) → 0/1/2 | Immediately call `Parameterize(weight)` to re-solve interior |
| 0/1/2 → 0/1/2 | Call `Parameterize(weight)` (re-solve interior keeping current boundary) |

---

## Component Changes

### `UVMapper::Weight` enum (`UVMapper.h`)

Reorder so MeanValue is first:

```cpp
enum class Weight { MeanValue, Uniform, Cotangent };
// indices:         0           1        2
```

`UVMapper.cpp` uses enum names in conditionals, not integer literals — no logic changes needed.

---

### `UVMapper::Result` (`UVMapper.h`)

Add `boundaryVerts` field so callers know which vertices are on the boundary:

```cpp
struct Result {
    std::unordered_map<int, glm::vec2> uvs;
    std::unordered_set<int> boundaryVerts;  // populated by Compute and ResolveInterior
    bool valid = false;
};
```

`Compute` must fill `boundaryVerts` from the boundary vertex list before returning.

---

### `UVMapper::ResolveInterior` (`UVMapper.h/.cpp`)

New public method:

```cpp
Result ResolveInterior(const TriMesh* mesh,
    const std::unordered_set<int>& faceSet,
    const std::unordered_map<int, glm::vec2>& currentUVs,
    Weight weight);
```

Implementation:
1. `FindBoundary(mesh, faceSet)` — get boundary vertex list.
2. Extract each boundary vertex's current UV from `currentUVs`. If any boundary vertex is missing from `currentUVs`, fall back to `Compute(mesh, faceSet, weight)`.
3. Call `SolveInterior(mesh, faceSet, boundaryUVs, weight, uvOut)`.
4. Return `Result{ merged uvOut, boundaryVerts, valid }`.

---

### `MainScene` (`MainScene.h/.cpp`)

**Modify `Parameterize`** (currently inline in `MainScene.h`):

```cpp
void Parameterize(UVMapper::Weight w) {
    auto& faces = selector->GetSelectedFaces();
    if (faces.empty()) return;
    if (pendingUV.valid)
        pendingUV = uvMapper->ResolveInterior(mesh, faces, pendingUV.uvs, w);
    else
        pendingUV = uvMapper->Compute(mesh, faces, w);
    mesh->UpdateUVBuffer(pendingUV.uvs, faces);
    mesh->SetUseTexture(mesh->GetTexID() != 0);
}
```

**Add `ResolveInteriorWithCurrentBoundary`**:

```cpp
// MainScene.h
void ResolveInteriorWithCurrentBoundary(UVMapper::Weight w);

// MainScene.cpp
void MainScene::ResolveInteriorWithCurrentBoundary(UVMapper::Weight w) {
    auto& faces = selector->GetSelectedFaces();
    if (!pendingUV.valid || faces.empty()) return;
    pendingUV = uvMapper->ResolveInterior(mesh, faces, pendingUV.uvs, w);
    mesh->UpdateUVBuffer(pendingUV.uvs, faces);
}
```

`MoveUVVertex` is unchanged.

---

### `ControlWindow` (`ControlWindow.h/.cpp`)

**`pendingWeight` default**: change from `-1` to `0` (MeanValue).

**Radio buttons** (replace existing three with four):

```cpp
ImGui::RadioButton("MeanValue", &pendingWeight, 0); ImGui::SameLine();
ImGui::RadioButton("Uniform",   &pendingWeight, 1); ImGui::SameLine();
ImGui::RadioButton("Cotangent", &pendingWeight, 2); ImGui::SameLine();
ImGui::RadioButton("Custom",    &pendingWeight, 3);
```

**Weight change logic** (replace current `if (pendingWeight != prevWeight && pendingWeight >= 0)`):

```cpp
if (pendingWeight != prevWeight) {
    if (pendingWeight == 3) {
        // Switched to Custom: no recompute
    } else {
        // Switched to a solver mode: re-solve
        targetScene->Parameterize((UVMapper::Weight)pendingWeight);
    }
}
```

**`+ New Texture` opens workflow**: immediately parameterize with MeanValue when the button is clicked:

```cpp
if (ImGui::Button("+ New Texture")) {
    showWorkflow = true;
    pendingWeight = 0;
    targetScene->Parameterize(UVMapper::Weight::MeanValue);
}
```

**Re-edit** (`doReEdit`): set `pendingWeight = 3` (Custom). The layer's existing UV layout is preserved and all vertices are freely draggable. No auto-compute is triggered on entry.

**Hover detection — restrict to boundary in non-Custom mode**:

```cpp
// In hover loop:
if (pendingWeight != 3) {
    // Non-custom: only boundary vertices are hoverable
    if (targetScene->GetPendingUV().boundaryVerts.count(idx) == 0) continue;
}
```

**Drag in progress — auto-resolve interior in non-Custom mode**:

```cpp
if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1) {
    // ... compute newUV, clamp ...
    targetScene->MoveUVVertex(draggingVertIdx, newUV);
    hoveredVertIdx = draggingVertIdx;
    if (pendingWeight != 3) {
        // Non-custom: re-solve interior each frame
        targetScene->ResolveInteriorWithCurrentBoundary((UVMapper::Weight)pendingWeight);
    }
}
```

**State reset on discard/confirm**: `pendingWeight` resets to `0` (MeanValue, ready for next new-texture session).

**Re-edit entry** (`doReEdit`): set `pendingWeight = 3` (Custom) to preserve existing vertex positions.

---

## Data Flow Summary

```
User drags boundary vertex (non-Custom)
  → ControlWindow: MoveUVVertex(vertIdx, newUV)
  → ControlWindow: ResolveInteriorWithCurrentBoundary(weight)
      → UVMapper::ResolveInterior (keep boundary, re-solve interior)
      → mesh->UpdateUVBuffer
  → 3D viewport updates with new interior positions

User switches Custom → MeanValue
  → ControlWindow: Parameterize(MeanValue)
      → UVMapper::ResolveInterior (current positions as boundary constraints)
      → mesh->UpdateUVBuffer

User switches any → Custom
  → No recompute; all vertices become freely draggable
```

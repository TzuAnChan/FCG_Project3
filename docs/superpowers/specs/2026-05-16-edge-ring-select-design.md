# Edge Ring Select Tool — Design Spec

**Date:** 2026-05-16  
**Context:** P3 batch face selection helper for ~40k-face meshes (e.g. Armadillo.obj)

---

## Goal

Add a standalone `EdgeRingTool` that lets the user click 2+ seed vertices, computes the shortest closed edge-path (cycle) through all of them on the mesh surface, divides the mesh into two face sets on either side of the ring, and hands the chosen half to the existing `Selector` MultiSelect state.

---

## State Machine

```
Idle → PickingSeeds → RingComputed
            ↑               |
            └─── Esc ───────┘
                            └─ Enter → Idle  (writes face set to Selector)
```

| State | Entry | Exit |
|-------|-------|------|
| `Idle` | startup / Deactivate | button click → PickingSeeds |
| `PickingSeeds` | Activate() | Enter (≥2 seeds) → RingComputed; Esc → Idle |
| `RingComputed` | ComputeRing() succeeds | Enter → Idle (confirm); Esc → Idle (cancel) |

---

## New File: `src/Component/EdgeRingTool.h/.cpp`

### Public Interface

```cpp
class EdgeRingTool {
public:
    enum class State { Idle, PickingSeeds, RingComputed };

    void Activate();
    void Deactivate();

    // Called by MainScene on left-click when tool is active
    void AddSeedVertex(int vertIdx);

    // Runs algorithm; returns false if seeds < 2 or flood fill fails
    bool ComputeRing(const TriMesh& mesh);

    void ToggleSide();
    void Clear();

    State GetState() const;
    const std::vector<int>&              GetSeedVertices() const;
    const std::vector<std::pair<int,int>>& GetRingEdges()  const;
    const std::unordered_set<int>&       GetActiveFaceSet() const;
};
```

### Private State

```cpp
State state;
std::vector<int> seedVertices;
std::vector<std::pair<int,int>> ringEdges;   // ordered edge pairs for rendering
std::unordered_set<int> sideA, sideB;
int activeSide = 0;                          // 0 = sideA, 1 = sideB
```

---

## Algorithm (inside `ComputeRing`)

### Step 1 — All-pairs shortest paths
For each pair of seed vertices, run Dijkstra on the mesh vertex graph.  
Edge weight = 3D Euclidean distance between adjacent vertices.  
Store results as `dist[i][j]` and `path[i][j]` (vertex index lists).

### Step 2 — Shortest Hamiltonian cycle through seed vertices
- **N ≤ 12:** Held-Karp DP — exact, O(2ᴺ · N²)
- **N > 12:** Greedy nearest-neighbor — approximate

Output: ordered sequence of seed vertices forming the optimal cycle.

### Step 3 — Assemble ring
Concatenate `path[seed_i][seed_{i+1}]` for consecutive pairs (wrapping around).  
Store resulting vertex sequence and derive `ringEdges` for rendering.

### Step 4 — Flood fill both sides
Mark all ring vertices as boundary.  
BFS from every non-ring face across non-boundary edges, assigning each face to sideA or sideB.  
If result is not exactly 2 components, return `false`.

---

## MainScene Changes

Add member: `EdgeRingTool ringTool;`

Add method: `void ActivateRingTool()` — calls `ringTool.Activate()`.

### Input Routing

Existing mouse/key handlers gain early-exit branches when tool is active:

| Event | Condition | Action |
|-------|-----------|--------|
| Left click | PickingSeeds | ray cast → nearest vertex on hit face → `ringTool.AddSeedVertex()` |
| Left click | Idle | unchanged — Selector handles it |
| Enter | PickingSeeds, ≥2 seeds | `ringTool.ComputeRing(mesh)`; show error hint if returns false |
| Tab | RingComputed | `ringTool.ToggleSide()` |
| Enter | RingComputed | `selector.SetSelectedFaces(ringTool.GetActiveFaceSet())`, `ringTool.Deactivate()` |
| Esc | any active state | `ringTool.Clear()`, `ringTool.Deactivate()` |

---

## ControlWindow Changes

**Page 0 (Controls):** Add `[Edge Ring Select]` button.  
Disabled when a pending UV layer exists (same guard as `+ New Texture`).  
On click: `mainScene.ActivateRingTool()`.

**Viewport hint overlay:**  
Rendered as a fixed ImGui window (no title bar, no background, no interaction) positioned at bottom-centre of the viewport.  
Visible only when `ringTool.GetState() != Idle`.

| State | Text |
|-------|------|
| PickingSeeds | `"Click vertices to add seed points  |  Enter: compute ring  |  Esc: cancel"` |
| RingComputed | `"Tab: switch side  |  Enter: confirm selection  |  Esc: cancel"` |

---

## Rendering Additions (inside `MainScene::Render`, after mesh draw, before UI pass)

Drawn after the existing Selector highlights, before the UI pass:

| Element | Style |
|---------|-------|
| Seed vertices | Cyan circles (GL_POINTS, size 10) |
| Ring edges | Yellow lines (GL_LINES, width 2) |
| Active-side faces | Reuse existing MultiSelect orange highlight |

---

## Error Handling

| Failure | Behaviour |
|---------|-----------|
| Enter pressed with < 2 seeds | No-op (hint text stays) |
| `ComputeRing` returns false | Stay in PickingSeeds; show one-frame error message in hint area: `"Ring failed — try different seed points"` |
| Flood fill produces ≠ 2 components | Same as above |

---

## Files Changed

| File | Change |
|------|--------|
| `src/Component/EdgeRingTool.h` | New |
| `src/Component/EdgeRingTool.cpp` | New |
| `src/Scene/MainScene.h` | Add `ringTool` member, `ActivateRingTool()` |
| `src/Scene/MainScene.cpp` | Input routing, render call |
| `src/Window/ControlWindow.h/.cpp` | Button + hint overlay |

# cg-gui-openmesh — Project Overview

**Stack:** C++17 · OpenGL 4.6 (GLEW) · GLFW · ImGui · OpenMesh · GLM · Eigen · stb_image · tinyfiledialogs · nlohmann/json  
**Entry point:** `cg-gui/main.cpp` → `App::Initialize()` → `App::Loop()`

---

## Components

### `App` — `src/App/App.h/.cpp`
GLFW window lifecycle and main loop. Creates the OpenGL context, initialises ImGui, wires GLFW callbacks (mouse, keyboard, scroll, resize) to `MainScene`, and drives the per-frame update/render/ImGui cycle. Starts the window maximised (`GLFW_MAXIMIZED`).

---

### `Camera` — `src/Component/Camera.h/.cpp`
Wraps view and projection matrices. `LookAt()` sets the view; `MainScene` computes the eye position from orbit/first-person state and calls `LookAt` each frame.

---

### `TriMesh` — `src/Component/TriMesh.h/.cpp`
Extends `OpenMesh::TriMesh_ArrayKernelT`. Owns all GPU buffers and shaders for the mesh:

| Buffer / Shader | Purpose |
|---|---|
| Phong VAO + VBOs | Default solid + wireframe rendering |
| `sVBOuv` (UV VBO, `GL_DYNAMIC_DRAW`) | Pending (editing) UV coordinates (location 2) |
| `programUV` (`mesh_uv.vp/.fp`) | Texture-mapped rendering for pending UV; discards fragments with `texCoord.x < 0`; supports `uRepeat` uniform |
| `FrozenLayer` list | One VAO + own UV VBO (`GL_STATIC_DRAW`) + texID per confirmed patch |
| `programFrozen` (`mesh_uv_frozen.vp/.fp`) | Renders each frozen layer; discards fragments with `texCoord.x < 0`; `uBlendMode` uniform for alpha; `uRepeat` for texture repeat; Phong specular |
| `programFrozenOpacity` (`mesh_uv_frozen_opacity.fp`) | PerLayerOpacity mode: scales each layer's alpha by `uOpacity`; applies optional grayscale × `uBaseColor` tint |
| Two-Pass FBOs + shaders | `GL_R32I` count FBO and `GL_RGBA16F` accum FBO, sized to the viewport; rebuilt on resize |

**`RenderMode` enum:** `Opaque` · `Blend` · `TwoPassBlend` · `PerLayerOpacity`

**Rendering order** (all within `glPolygonOffset` block):
1. Phong solid — base depth; MVP UBO updated every frame unconditionally (not inside wireframe block)
2. FrozenLayers at offset `(-1, -1)` — behaviour depends on `RenderMode`:
   - **Opaque**: drawn index 0 → n-1 with `GL_LEQUAL`, alpha forced to 1
   - **Blend**: same draw order, texture alpha preserved
   - **TwoPassBlend**: three-pass pipeline (see below)
   - **PerLayerOpacity**: drawn with `programFrozenOpacity`; each layer uses its own `opacity` and optional tint; blending enabled
3. Pending UV at offset `(-2, -2)` — always above all frozen layers
4. Wireframe lines — only when `showWireframe = true`

**TwoPassBlend pipeline** (frozen layers only; pending UV unaffected; `uRepeat` intentionally not plumbed here per design):
- **Pass 1 — Count**: all visible frozen layers are rendered to a `GL_R32I` FBO; each covered fragment atomically increments a per-pixel counter via image store. Result: every screen pixel knows how many layers cover it (N).
- **Pass 2 — Accum**: all visible frozen layers are rendered to a `GL_RGBA16F` FBO with additive blending (`GL_ONE, GL_ONE`); each fragment outputs its lit texture colour divided by N. Result: each pixel holds the equal-weight average of all covering layers' colours, with the averaged texture alpha in the alpha channel.
- **Pass 3 — Composite**: the main mesh VAO is rendered once more onto the default framebuffer; fragments where N = 0 are discarded (Phong shows through), fragments where N ≥ 1 output the accumulated colour (including accumulated alpha), replacing the Phong base.

Net visual effect: non-overlapping patch areas appear at full opacity; overlapping areas show a 50/50 (or 1/N) blend of all covering textures. Semi-transparent textures blend with the Phong base via their averaged alpha.

**`FrozenLayer` struct:** `{ vao, uvVBO, texID, visible=true, opacity=1.0f, uvRepeat={1,1}, tintEnabled=false, baseColor={1,1,1} }`.

**Key methods:**

| Method | Signature |
|---|---|
| `UpdateUVBuffer` | `(uvMap, faceSet = {})` — uploads to `sVBOuv`; with faceSet, non-selected faces get fallback `(-1,-1)` |
| `AddFrozenLayer` | `(uvMap, texID, faceSet = {}, repeat = {1,1})` — creates new VAO/VBO, `GL_STATIC_DRAW` |
| `UpdateFrozenLayer` | `(index, uvMap, texID, faceSet = {}, repeat = {1,1})` — re-uploads UV VBO for layer i, sets `visible = true` |
| `RemoveFrozenLayer` | `(index)` |
| `ClearFrozenLayers` | `()` |
| `SetFrozenLayerVisible` | `(index, visible)` — hides layer during re-edit |
| `SetFrozenLayerOpacity` | `(index, opacity)` — sets per-layer alpha scalar |
| `SetFrozenLayerTint` | `(index, enabled, color)` — enables grayscale × base-color tint |
| `MoveFrozenLayer` | `(from, to)` — reorders GPU struct list |
| `BindTexture` | `(texID)` — sets pending texture |
| `SetUseTexture` | `(bool)` — enables/disables pending UV rendering pass |
| `SetPendingRepeat` | `(vec2)` — sets `uRepeat` for the pending UV shader |
| `SetShowWireframe` | `(bool)` — enables/disables wireframe overlay |
| `Render` | `(proj, view, RenderMode)` |

---

### `Selector` — `src/Component/Selector.h/.cpp`
Ray-face intersection and interactive selection. Three modes:

| Mode | Behaviour |
|---|---|
| `Face` | Highlights the single nearest face (orange edge outline) |
| `Vertex` | Highlights the nearest vertex on the hit face |
| `MultiSelect` | Grows/shrinks a connected set of faces; enforces edge-adjacency on add, BFS connectivity on remove; draws only boundary edges of the selected region |

Internals: Möller–Trumbore ray cast over all faces (`MollerTrumbore` is now `const`); `IsFaceSetConnected()` (BFS via `cff_begin`); `RebuildHighlightBuffers()` rebuilds GL line/point VBOs each pick.

`SetSelectedFaces(faces)` — bulk-assigns the selected set (used by `ReEditLayer` to restore a frozen layer's face selection).

---

### `EdgeRingTool` — `src/Component/EdgeRingTool.h/.cpp`
Batch-selection tool that lets the user pick seed vertices and computes a closed edge ring dividing the mesh into two face sets.

**State machine:** `Idle` → `PickingSeeds` → `RingComputed`

**Algorithm:**
1. **Dijkstra** — run once per seed vertex to get all-pairs geodesic distances on the vertex graph
2. **Shortest Hamiltonian cycle** — for ≤12 seeds: exact Held-Karp DP; for >12 seeds: greedy nearest-neighbour
3. **Path assembly** — concatenate per-segment Dijkstra paths into one clean ring (strip duplicate junction vertices)
4. **Flood fill** — treat ring edges as cut edges; BFS over faces; must produce exactly 2 connected components (`sideA`, `sideB`)

`ToggleSide()` switches which component is returned as `GetActiveFaceSet()`. `Clear()` is called on model load to prevent stale vertex indices causing out-of-bounds access.

**UI integration (in `MainScene` / `ControlWindow`):** "Edge Ring Select" button activates the tool; vertex clicks in Vertex mode are routed to `AddSeedVertex`; the active face set is transferred to `Selector` when the ring is computed. Overlay rendered via `ring_line` / `ring_point` shader pair.

---

### `UVMapper` — `src/Component/UVMapper.h/.cpp`
Computes a UV parameterisation for a set of faces. Pipeline:

1. **`FindBoundary`** — collects half-edges whose reverse is absent (boundary); walks them into a single ordered loop; returns empty if not a single closed loop.
2. **`MapBoundaryToCircle`** — distributes boundary vertices by cumulative arc length onto the unit circle.
3. **`SolveInterior`** — builds a sparse linear system (one row per interior vertex) and solves `A·u = b_u`, `A·v = b_v` with `Eigen::SparseLU`. The matrix is assembled via `setFromTriplets`; neighbours are found by walking each vertex's incident faces (`cvf_iter`) in O(N).

> **Performance (2026-06-08):** the matrix assembly previously used scattered `A.insert(r,c)` into a column-major sparse matrix (~O(nnz²)). For a large selection (N≈33.7k interior verts, 67.5k faces) this froze the UI for ~101 s. Switching to `setFromTriplets` (plus O(N) neighbour search) cut assembly from ~100871 ms to ~279 ms (**~360×**); full `Compute` dropped ~101 s → ~0.76 s (**~130×**). Remaining cost is now split fairly evenly between assembly (~280 ms), `SparseLU` (~290 ms) and `FindBoundary` (~170 ms). See `superpowers/specs/2026-06-07-uvmapper-neighbor-opt-design.md`.

Weighting methods (`UVMapper::Weight`):

| Weight | Formula |
|---|---|
| `Uniform` | `w_ij = 1 / deg(i)` |
| `Cotangent` | `w_ij = (cot α + cot β) / 2`, clamped to ±10 |
| `MeanValue` | `w_ij = (tan(θ/2) + tan(φ/2)) / |e_ij|`; θ, φ are angles **at vertex i** |

All rows are normalised to sum to 1. `Result` struct contains `{ uvs, boundaryVerts, valid }`. `ResolveInterior` re-solves interior vertices from fixed current boundary positions (used during drag).

---

### `UVPatchStore` — `src/Component/UVPatchStore.h/.cpp`
JSON serialisation for UV layers. Each `LayerData` holds:

| Field | Type | Purpose |
|---|---|---|
| `uvs` | `unordered_map<int, vec2>` | Final (post-transform) UVs for rendering |
| `baseUVs` | `unordered_map<int, vec2>` | Pre-transform snapshot; empty on legacy layers |
| `texturePath` | `string` | |
| `faceSet` | `unordered_set<int>` | Faces selected when UV was computed |
| `uvRotationDeg` | `float` | Saved rotation (degrees) |
| `uvTranslation` | `vec2` | Saved translation in UV space |
| `uvScale` | `float` | Saved uniform scale |
| `uvRepeat` | `vec2` | Saved texture repeat (U, V); default `{1,1}` |
| `uvFlipH` / `uvFlipV` | `bool` | Saved flip state |
| `opacity` | `float` | Per-layer alpha scalar; default `1.0` |
| `tintEnabled` | `bool` | Whether grayscale × base-color tint is active |
| `baseColor` | `vec3` | Tint base color; default `{1,1,1}` |

`baseUVs` and all transform fields are used to restore the editing state when a layer is re-edited. Legacy layers (loaded from old JSON) have empty `baseUVs`; re-editing them falls back to `uvs`.

`face_set` is omitted in legacy files; loads as empty set. `base_color` is guarded against malformed arrays on read.

Methods: `SaveLayers(layers, path)`, `LoadLayers(path)`.

---

### `MainScene` — `src/Scene/MainScene.h/.cpp`
Scene orchestrator. Owns `Camera`, `TriMesh`, `Selector`, `UVMapper`, `UVPatchStore`, `EdgeRingTool`.

**Camera modes:** Orbit (right-drag azimuth/elevation, scroll distance) · First-person (WASD/QE + right-drag look, `fpSpeed = 0.25`).

**`UVEditInfo` struct** (defined in `MainScene.h`, used to transfer transform state between `ControlWindow` and `MainScene`):

| Field | Type |
|---|---|
| `baseUVs` | `unordered_map<int, vec2>` |
| `rotationDeg` | `float` |
| `translation` | `vec2` |
| `scale` | `float` |
| `uvRepeat` | `vec2` |
| `flipH` / `flipV` | `bool` |

**UV workflow actions:**

| Method | Behaviour |
|---|---|
| `Parameterize(weight)` | Runs `UVMapper::Compute` on selected faces, uploads result to `sVBOuv` with faceSet filter |
| `ConfirmUV(info)` | Moves pending UV → new frozen layer; stores `LayerData` with faceSet and full transform state from `info`; clears pending state |
| `ReEditLayer(i)` → `UVEditInfo` | Copies layer i data into pending state; loads base UVs (falls back to `uvs` for legacy layers); reloads texture; restores multiselect; hides layer i; returns saved transform state |
| `UpdateFrozenLayer(i, info)` | Writes pending UV/texture/faceSet and transform state from `info` back to frozen layer i; clears pending state |
| `MoveFrozenLayer(from, to)` | Reorders both `frozenLayerInfos` and `mesh->MoveFrozenLayer` |
| `RemoveFrozenLayer(index)` | Removes from both `frozenLayerInfos` and `TriMesh` |
| `SetFrozenLayerVisible(index, visible)` | Delegates to `TriMesh` |
| `SetFrozenLayerOpacity(index, opacity)` | Updates `LayerData.opacity` and delegates to `TriMesh` |
| `SetFrozenLayerTint(index, enabled, color)` | Updates `LayerData` tint fields and delegates to `TriMesh` |
| `DiscardPendingUV()` | Restores visibility of `pendingSourceIndex` layer if re-editing; clears pending UV/texture |
| `LoadTexture()` | Opens file dialog, uploads image (forced RGBA), deletes previous pending texture, returns `GLuint` |
| `MoveUVVertex(vertIdx, newUV)` | Updates `pendingUV.uvs[vertIdx]` and re-uploads UV buffer |
| `MoveUVVertices(newUVs)` | Batch-updates multiple UV positions in a single buffer upload (used by `ApplyUVTransform`) |
| `ResolveInteriorWithCurrentBoundary(weight)` | Re-solves interior vertices using current boundary positions |
| `ActivateRingTool()` | Activates `EdgeRingTool` and switches Selector to Vertex mode |
| `SaveUVPatch()` / `LoadUVPatch()` | Delegates to `UVPatchStore`; load also re-uploads GL textures (forced RGBA) |
| `ClearUVs()` | Clears all frozen layers and pending state |
| `LoadModel()` | Opens file dialog, reloads mesh, resets all UV state, calls `ringTool.Clear()` |

**State fields:** `pendingSourceIndex` (-1 = new layer, ≥0 = re-editing layer i) · `renderMode` · `frozenLayerInfos` · `pendingUV` · `currentTexturePath` · `ringTool` · `ringComputeFailed`.

---

### `ControlWindow` — `src/Window/ControlWindow.h/.cpp`
ImGui UI. Fixed position at `(100, 90)`, `NoMove`. Font scale **2.0×**. Two pages toggled by radio buttons at the top:

**Page 0 — Controls:**
Camera mode · Selection mode · Highlight colours · Load Model · UV Patches (Save/Load/Clear) · Render Mode (Opaque / Blend / Two-Pass Blend / Per-Layer Opacity) · Wireframe checkbox · `+ New Texture` (disabled unless MultiSelect with ≥1 face selected) · **Edge Ring Select** button (disabled while a workflow is open)

**Page 1 — Layers:**
List of confirmed frozen layers (ascending order: L0 at top, L(n-1) at bottom; L(n-1) renders on top in 3D). Each row has:
- `==` drag handle (drag-to-reorder)
- `Layer i - <filename>` selectable row (click to re-edit, or queue behind Discard modal)
- `[Delete]` button
- `Opacity` DragFloat (0–1) → calls `SetFrozenLayerOpacity`
- `Tint` checkbox + `Base` ColorEdit3 → calls `SetFrozenLayerTint`

Gap zones between rows are 16 px tall for drop targeting. `pendingSourceIndex` is kept in sync on delete and reorder.

While a layer is being edited, a highlighted `[EDITING] <filename>` row appears at the bottom (not draggable, no Delete).

**Texture Workflow window** (floating, initial position `(2297, 26)` / size `786×1359` on `FirstUseEver`, font 2.0×, `NoCollapse`):

*Canvas:*
- Dark grey until texture loaded; then texture background + green UV wireframe overlay
- Scroll to zoom (mouse-centred, clamped 1×–10×); pan follows zoom
- Hover nearest vertex to highlight (white circle); click-drag to move it
- In non-Custom modes only boundary vertices are draggable; interior re-solves each drag frame via `ResolveInteriorWithCurrentBoundary`

*Transform section* (visible once texture is loaded):
- `Rotation (deg)` — `DragFloat`, step 0.5°; rotates UV patch around its centroid
- `Translation` — `DragFloat2`, step 0.001; shifts in UV space
- `Scale` — `DragFloat`, range 0.01–10, step 0.01; uniform scale around centroid
- `Repeat U` / `Repeat V` — `DragFloat`, range 0.1–20; directly sets `uRepeat` on the pending shader (does **not** modify UV vertex positions; not part of transform pipeline)
- `Flip H` / `Flip V` — toggle buttons; flip around centroid before rotation
- `Reset Transform` — restores all fields to neutral (including Repeat back to `{1,1}`) and moves vertices back to base positions

Transform (rotation / translation / scale / flip) is applied via `ApplyUVTransform()`, which reads `uvBaseUVs`, applies flip → rotation → scale → translation, then calls **`MoveUVVertices`** (batch) for a single UV-buffer upload per transform change. The centroid is cached in `uvCentroid` and only recomputed via `RecomputeUVCentroid()` when `uvBaseUVs` is freshly snapshotted — not during per-vertex drag.

> **Performance (2026-06-09):** previously `ApplyUVTransform` called `MoveUVVertex` per vertex, causing one `glBufferSubData` call per vertex. Changed to batch all position writes into a local map and call `MoveUVVertices` once, giving a single buffer upload per transform event.

Vertex drag while transform is active: computes the inverse transform of the mouse UV via `InverseTransformUV()`, stores it in `uvBaseUVs[draggingVertIdx]`, then calls `ApplyUVTransform()`. In non-Custom mode also syncs `uvBaseUVs` for all interior vertices after each interior re-solve.

*Weight radio buttons:* MeanValue · Uniform · Cotangent · Custom. Switching to non-Custom re-parameterizes and re-snapshots `uvBaseUVs`; recomputes centroid; does not auto-re-apply current transform. Switching to Custom preserves current vertex positions unchanged.

*Confirm / Discard:* visible only after texture loaded. Confirm opens the Confirm Edit modal when re-editing, otherwise creates a new layer.

**Discard modal** (fixed at `(1110, 700)`, 2.0× font):
Cancel · Discard (calls `DiscardPendingUV`, resets all pending state including transform, closes workflow). If a re-edit was queued, starts it immediately after discard.

**Confirm Edit modal** (re-edit only, fixed at `(1110, 700)`):
Replace Layer i (calls `UpdateFrozenLayer(i, info)`) · Add as New (calls `ConfirmUV(info)`) · Cancel

**Transform state fields** (all in `ControlWindow`):

| Field | Purpose |
|---|---|
| `uvBaseUVs` | Pre-transform UV snapshot; source of truth for `ApplyUVTransform` |
| `uvCentroid` | Cached centroid of `uvBaseUVs`; fixed during drag |
| `uvRotationDeg`, `uvTranslation`, `uvScale` | Current transform parameters |
| `uvRepeat` | Texture repeat (U, V); applied directly to shader, not to vertex positions |
| `uvFlipH`, `uvFlipV` | Current flip state |

**Private helpers:**

| Method | Purpose |
|---|---|
| `RecomputeUVCentroid()` | Recomputes `uvCentroid` from `uvBaseUVs`; call after each full re-snapshot |
| `ApplyUVTransform()` | Applies current transform to every vertex in `uvBaseUVs` via `MoveUVVertices` (batch) |
| `InverseTransformUV(finalUV)` | Returns the base UV that would transform to `finalUV`; used during drag |

---

## Spec → Components

| Spec | Components touched |
|------|-------------------|
| [`2026-05-04-phase2-design.md`](superpowers/specs/2026-05-04-phase2-design.md) | `Selector` (MultiSelect mode), `UVMapper` (new), `UVPatchStore` (new), `TriMesh` (UV VBO + frozen layers), `MainScene` (UV workflow methods), `ControlWindow` (UV UI) |
| [`2026-05-07-texture-workflow-ux.md`](superpowers/specs/2026-05-07-texture-workflow-ux.md) | `ControlWindow` (workflow window, page tabs, Discard modal), `MainScene` (`LoadTexture` return type, `DiscardPendingUV`, `GetCurrentTexturePath`), `App` (window maximise) |
| [`2026-05-07-frozen-layer-v2-design.md`](superpowers/specs/2026-05-07-frozen-layer-v2-design.md) | `UVPatchStore` (`faceSet` in `LayerData`), `TriMesh` (`FrozenLayer.visible`, `MoveFrozenLayer`, `UpdateFrozenLayer`, `RenderMode`, blend shader), `MainScene` (`ReEditLayer`, `UpdateFrozenLayer`, `MoveFrozenLayer`, `pendingSourceIndex`), `ControlWindow` (Layers page rewrite, re-edit flow, drag reorder, Confirm Edit modal) |
| [`2026-05-09-two-pass-blend-design.md`](superpowers/specs/2026-05-09-two-pass-blend-design.md) | `TriMesh` (Two-Pass FBOs + count/accum/composite shaders, `RenderMode::TwoPassBlend`), `MainScene` (FBO init/resize wiring), `ControlWindow` (third Render Mode radio button) |
| [`2026-05-09-uv-vertex-drag-design.md`](superpowers/specs/2026-05-09-uv-vertex-drag-design.md) | `MainScene` (`MoveUVVertex`, `ResolveInteriorWithCurrentBoundary`), `ControlWindow` (canvas hover/drag/zoom/pan interaction) |
| [`2026-05-09-uv-weight-custom-mode-design.md`](superpowers/specs/2026-05-09-uv-weight-custom-mode-design.md) | `ControlWindow` (Custom weight option, boundary-only hover in non-Custom mode) |
| [`2026-05-10-uv-canvas-zoom-design.md`](superpowers/specs/2026-05-10-uv-canvas-zoom-design.md) | `ControlWindow` (scroll-to-zoom, mouse-centred pan, `zoomScale`/`panOffset` state) |
| [`2026-05-12-uv-transform-controls-design.md`](superpowers/specs/2026-05-12-uv-transform-controls-design.md) | `UVPatchStore` (`baseUVs` + transform fields in `LayerData`), `MainScene` (`UVEditInfo` struct, updated `ConfirmUV`/`ReEditLayer`/`UpdateFrozenLayer` signatures), `ControlWindow` (Transform UI section, `ApplyUVTransform`, `InverseTransformUV`, `RecomputeUVCentroid`, lifecycle wiring, drag inverse-transform) |
| [`2026-05-16-texture-repeat-design.md`](superpowers/specs/2026-05-16-texture-repeat-design.md) | `TriMesh` (`uRepeat` uniform in UV shaders, `SetPendingRepeat`), `UVPatchStore` (`uvRepeat` in `LayerData`), `MainScene` (repeat wired through confirm/re-edit/update, `UVEditInfo.uvRepeat`), `ControlWindow` (Repeat U/V DragFloat controls, Reset clears repeat) |
| [`2026-05-16-blend-weight-design.md`](superpowers/specs/2026-05-16-blend-weight-design.md) | `TriMesh` (`programFrozenOpacity`, `FrozenLayer.opacity`, `RenderMode::PerLayerOpacity`), `MainScene` (`SetFrozenLayerOpacity`), `ControlWindow` (4th Render Mode radio button), `UVPatchStore` (`opacity` in `LayerData`) |
| [`2026-05-16-phong-specular-design.md`](superpowers/specs/2026-05-16-phong-specular-design.md) | `TriMesh` (Phong specular term added to `mesh_uv_frozen.fp` and `mesh_uv.fp`) |
| [`2026-05-16-edge-ring-select-design.md`](superpowers/specs/2026-05-16-edge-ring-select-design.md) | `EdgeRingTool` (new), `MainScene` (`ringTool`, `ActivateRingTool`, ring overlay render resources), `ControlWindow` (Edge Ring Select button, hint overlay) |
| [`2026-06-07-wireframe-toggle-design.md`](superpowers/specs/2026-06-07-wireframe-toggle-design.md) | `TriMesh` (`showWireframe` flag, render guard, MVP UBO update moved outside wireframe block), `MainScene` (`GetShowWireframe`/`SetShowWireframe`), `ControlWindow` (Wireframe checkbox) |
| [`2026-06-07-per-layer-tint-design.md`](superpowers/specs/2026-06-07-per-layer-tint-design.md) | `TriMesh` (`FrozenLayer.tintEnabled/baseColor`, `SetFrozenLayerTint`, tint uniforms in `programFrozenOpacity`), `MainScene` (`SetFrozenLayerTint`, load-restore), `UVPatchStore` (`tintEnabled`/`baseColor` in `LayerData`), `ControlWindow` (Tint checkbox + color picker per layer) |
| [`2026-06-07-uvmapper-neighbor-opt-design.md`](superpowers/specs/2026-06-07-uvmapper-neighbor-opt-design.md) | `UVMapper` (O(N) neighbour search via `cvf_iter`) |
| [`2026-06-08-uvmapper-setfromtriplets.md`](superpowers/specs/2026-06-08-uvmapper-setfromtriplets.md) | `UVMapper` (`setFromTriplets` matrix assembly, ~130× `Compute` speedup) |

---

## Component → Specs (oldest → newest)

| Component | Specs |
|-----------|-------|
| `App` | `2026-05-07-texture-workflow-ux` |
| `Camera` | *(foundational, no spec)* |
| `TriMesh` | `2026-05-04-phase2` → `2026-05-07-frozen-layer-v2` → `2026-05-09-two-pass-blend` → `2026-05-16-texture-repeat` → `2026-05-16-blend-weight` → `2026-05-16-phong-specular` → `2026-06-07-wireframe-toggle` → `2026-06-07-per-layer-tint` |
| `Selector` | `2026-05-04-phase2` |
| `EdgeRingTool` | `2026-05-16-edge-ring-select` |
| `UVMapper` | `2026-05-04-phase2` → `2026-06-07-uvmapper-neighbor-opt` → `2026-06-08-uvmapper-setfromtriplets` |
| `UVPatchStore` | `2026-05-04-phase2` → `2026-05-07-frozen-layer-v2` → `2026-05-12-uv-transform-controls` → `2026-05-16-texture-repeat` → `2026-05-16-blend-weight` → `2026-06-07-per-layer-tint` |
| `MainScene` | `2026-05-04-phase2` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2` → `2026-05-09-two-pass-blend` → `2026-05-09-uv-vertex-drag` → `2026-05-12-uv-transform-controls` → `2026-05-16-texture-repeat` → `2026-05-16-blend-weight` → `2026-05-16-edge-ring-select` → `2026-06-07-wireframe-toggle` → `2026-06-07-per-layer-tint` |
| `ControlWindow` | `2026-05-04-phase2` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2` → `2026-05-09-two-pass-blend` → `2026-05-09-uv-vertex-drag` → `2026-05-09-uv-weight-custom-mode` → `2026-05-10-uv-canvas-zoom` → `2026-05-12-uv-transform-controls` → `2026-05-16-texture-repeat` → `2026-05-16-blend-weight` → `2026-05-16-edge-ring-select` → `2026-06-07-wireframe-toggle` → `2026-06-07-per-layer-tint` → `2026-06-09-uv-transform-batch` |

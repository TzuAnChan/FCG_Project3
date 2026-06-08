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
| `programUV` (`mesh_uv.vp/.fp`) | Texture-mapped rendering for pending UV; discards fragments with `texCoord.x < 0` |
| `FrozenLayer` list | One VAO + own UV VBO (`GL_STATIC_DRAW`) + texID per confirmed patch |
| `programFrozen` (`mesh_uv_frozen.vp/.fp`) | Renders each frozen layer; discards fragments with `texCoord.x < 0`; supports blend mode via `uniform bool uBlendMode` |
| Two-Pass FBOs + shaders | `GL_R32I` count FBO and `GL_RGBA16F` accum FBO, sized to the viewport; rebuilt on resize |

**Rendering order** (all within `glPolygonOffset` block):
1. Phong solid — base depth
2. FrozenLayers at offset `(-1, -1)` — behaviour depends on `RenderMode`:
   - **Opaque**: drawn index 0 → n-1 with `GL_LEQUAL`, alpha forced to 1
   - **Blend**: same draw order, texture alpha preserved
   - **TwoPassBlend**: three-pass pipeline (see below)
3. Pending UV at offset `(-2, -2)` — always above all frozen layers

**TwoPassBlend pipeline** (frozen layers only; pending UV unaffected):
- **Pass 1 — Count**: all visible frozen layers are rendered to a `GL_R32I` FBO; each covered fragment atomically increments a per-pixel counter. Result: every screen pixel knows how many layers cover it (N).
- **Pass 2 — Accum**: all visible frozen layers are rendered to a `GL_RGBA16F` FBO with additive blending (`GL_ONE, GL_ONE`); each fragment outputs its lit texture colour divided by N. Result: each pixel holds the equal-weight average of all covering layers' colours, with the averaged texture alpha in the alpha channel.
- **Pass 3 — Composite**: the main mesh VAO is rendered once more onto the default framebuffer; fragments where N = 0 are discarded (Phong shows through), fragments where N ≥ 1 output the accumulated colour (including accumulated alpha), replacing the Phong base.

Net visual effect: non-overlapping patch areas appear at full opacity; overlapping areas show a 50/50 (or 1/N) blend of all covering textures. Semi-transparent textures blend with the Phong base via their averaged alpha.

**Key methods:**

| Method | Signature |
|---|---|
| `UpdateUVBuffer` | `(uvMap, faceSet = {})` — uploads to `sVBOuv`; with faceSet, non-selected faces get fallback `(-1,-1)` |
| `AddFrozenLayer` | `(uvMap, texID, faceSet = {})` — creates new VAO/VBO, `GL_STATIC_DRAW` |
| `UpdateFrozenLayer` | `(index, uvMap, texID, faceSet = {})` — re-uploads UV VBO for layer i, sets `visible = true` |
| `RemoveFrozenLayer` | `(index)` |
| `ClearFrozenLayers` | `()` |
| `SetFrozenLayerVisible` | `(index, visible)` — hides layer during re-edit |
| `MoveFrozenLayer` | `(from, to)` — reorders GPU struct list |
| `BindTexture` | `(texID)` — sets pending texture |
| `SetUseTexture` | `(bool)` — enables/disables pending UV rendering pass |
| `Render` | `(proj, view, RenderMode)` |

`FrozenLayer` struct: `{ vao, uvVBO, texID, visible = true }`.

---

### `Selector` — `src/Component/Selector.h/.cpp`
Ray-face intersection and interactive selection. Three modes:

| Mode | Behaviour |
|---|---|
| `Face` | Highlights the single nearest face (orange edge outline) |
| `Vertex` | Highlights the nearest vertex on the hit face |
| `MultiSelect` | Grows/shrinks a connected set of faces; enforces edge-adjacency on add, BFS connectivity on remove; draws only boundary edges of the selected region |

Internals: Möller–Trumbore ray cast over all faces; `IsFaceSetConnected()` (BFS via `cff_begin`); `RebuildHighlightBuffers()` rebuilds GL line/point VBOs each pick.

`SetSelectedFaces(faces)` — bulk-assigns the selected set (used by `ReEditLayer` to restore a frozen layer's face selection).

---

### `UVMapper` — `src/Component/UVMapper.h/.cpp`
Computes a UV parameterisation for a set of faces. Pipeline:

1. **`FindBoundary`** — collects half-edges whose reverse is absent (boundary); walks them into a single ordered loop; returns empty if not a single closed loop.
2. **`MapBoundaryToCircle`** — distributes boundary vertices by cumulative arc length onto the unit circle.
3. **`SolveInterior`** — builds a sparse linear system (one row per interior vertex) and solves `A·u = b_u`, `A·v = b_v` with `Eigen::SparseLU`. The matrix is assembled via `setFromTriplets`; neighbours are found by walking each vertex's incident faces (`cvf_iter`).

> **Performance (2026-06-08):** the matrix assembly previously used scattered `A.insert(r,c)` into a column-major sparse matrix (~O(nnz²)). For a large selection (N≈33.7k interior verts, 67.5k faces) this froze the UI for ~101 s. Switching to `setFromTriplets` (plus O(N) neighbour search) cut assembly from ~100871 ms to ~279 ms (**~360×**); full `Compute` dropped ~101 s → ~0.76 s (**~130×**). Remaining cost is now split fairly evenly between assembly (~280 ms), `SparseLU` (~290 ms) and `FindBoundary` (~170 ms). See `superpowers/specs/2026-06-07-uvmapper-neighbor-opt-design.md`.

Weighting methods (`UVMapper::Weight`):

| Weight | Formula |
|---|---|
| `Uniform` | `w_ij = 1 / deg(i)` |
| `Cotangent` | `w_ij = (cot α + cot β) / 2`, clamped to ±10 |
| `MeanValue` | `w_ij = (tan(θ/2) + tan(φ/2)) / |e_ij|`; θ, φ are angles **at vertex i** |

All rows are normalised to sum to 1. Returns `Result{ uvs, valid }`.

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
| `uvFlipH` / `uvFlipV` | `bool` | Saved flip state |

`baseUVs` and all transform fields are used to restore the editing state when a layer is re-edited. Legacy layers (loaded from old JSON) have empty `baseUVs`; re-editing them falls back to `uvs`.

```json
{
  "layers": [
    {
      "texture_path": "...",
      "face_set": [3, 7, 12],
      "patch": [{"vertex_idx": 42, "u": 0.31, "v": 0.72}]
    }
  ]
}
```

`face_set` is omitted in legacy files; loads as empty set (re-edit will restore empty multiselect).

Methods: `SaveLayers(layers, path)`, `LoadLayers(path)`.

---

### `MainScene` — `src/Scene/MainScene.h/.cpp`
Scene orchestrator. Owns `Camera`, `TriMesh`, `Selector`, `UVMapper`, `UVPatchStore`.

**Camera modes:** Orbit (right-drag azimuth/elevation, scroll distance) · First-person (WASD/QE + right-drag look, `fpSpeed = 0.25`).

**`UVEditInfo` struct** (defined in `MainScene.h`, used to transfer transform state between `ControlWindow` and `MainScene`):

| Field | Type |
|---|---|
| `baseUVs` | `unordered_map<int, vec2>` |
| `rotationDeg` | `float` |
| `translation` | `vec2` |
| `scale` | `float` |
| `flipH` / `flipV` | `bool` |

**UV workflow actions:**

| Method | Behaviour |
|---|---|
| `Parameterize(weight)` | Runs `UVMapper::Compute` on selected faces, uploads result to `sVBOuv` with faceSet filter |
| `ConfirmUV(info)` | Moves pending UV → new frozen layer; stores `LayerData` with faceSet and full transform state from `info`; clears pending state |
| `ReEditLayer(i)` → `UVEditInfo` | Copies layer i data into pending state; loads base UVs (falls back to `uvs` for legacy layers); reloads texture; restores multiselect; hides layer i; returns saved transform state |
| `UpdateFrozenLayer(i, info)` | Writes pending UV/texture/faceSet and transform state from `info` back to frozen layer i; clears pending state |
| `MoveFrozenLayer(from, to)` | Reorders both `frozenLayerInfos` and `mesh->MoveFrozenLayer` |
| `SetFrozenLayerVisible(index, visible)` | Delegates to `TriMesh` |
| `DiscardPendingUV()` | Restores visibility of `pendingSourceIndex` layer if re-editing; clears pending UV/texture |
| `LoadTexture()` | Opens file dialog, uploads image (forced RGBA), deletes previous pending texture, returns `GLuint` |
| `MoveUVVertex(vertIdx, newUV)` | Updates `pendingUV.uvs[vertIdx]` and re-uploads UV buffer |
| `ResolveInteriorWithCurrentBoundary(weight)` | Re-solves interior vertices using current boundary positions |
| `SaveUVPatch()` / `LoadUVPatch()` | Delegates to `UVPatchStore`; load also re-uploads GL textures |
| `ClearUVs()` | Clears all frozen layers and pending state |
| `LoadModel()` | Opens file dialog, reloads mesh, resets all UV state |

**State fields:** `pendingSourceIndex` (-1 = new layer, ≥0 = re-editing layer i) · `renderMode` (Opaque/Blend/TwoPassBlend) · `frozenLayerInfos` · `pendingUV` · `currentTexturePath`.

---

### `ControlWindow` — `src/Window/ControlWindow.h/.cpp`
ImGui UI. Fixed position at `(100, 90)`, `NoMove`. Two pages toggled by radio buttons at the top:

**Page 0 — Controls:**
Camera mode · Selection mode · Highlight colours · Load Model · UV Patches (Save/Load/Clear) · Render Mode (Opaque / Blend / Two-Pass Blend) · `+ New Texture` (disabled unless MultiSelect with ≥1 face selected)

**Page 1 — Layers:**
List of confirmed frozen layers, each with a `==` drag handle (drag-to-reorder) and `[Delete]` button. Clicking a layer row triggers re-edit (or queues it behind the Discard modal if a pending layer already exists). While a layer is being edited, a highlighted `[EDITING] <filename>` row appears at the bottom (not draggable, no Delete). Gap zones between rows are 16px tall for easy drop targeting.

**Texture Workflow window** (floating, fixed at `(1930, 80)`, `NoMove`, 1.5× font, opens on `+ New Texture` or re-edit):

*Canvas:*
- Dark grey until texture loaded; then texture background + green UV wireframe overlay
- Scroll to zoom (mouse-centred, clamped 1×–10×); pan follows zoom
- Hover nearest vertex to highlight (white circle); click-drag to move it
- In non-Custom modes only boundary vertices are draggable; interior re-solves each drag frame via `ResolveInteriorWithCurrentBoundary`

*Transform section* (visible once texture is loaded, above weight radio buttons):
- `Rotation (deg)` — `DragFloat`, step 0.5°; rotates UV patch around its centroid
- `Translation` — `DragFloat2`, step 0.001; shifts in UV space
- `Scale` — `DragFloat`, range 0.01–10, step 0.01; uniform scale around centroid
- `Flip H` / `Flip V` — toggle buttons; flip around centroid before rotation
- `Reset Transform` — restores all fields to neutral and moves vertices back to base positions

Transform is applied via `ApplyUVTransform()` (reads `uvBaseUVs`, applies flip → rotation → scale → translation, calls `MoveUVVertex` for each vertex). The centroid is cached in `uvCentroid` and only recomputed via `RecomputeUVCentroid()` when `uvBaseUVs` is freshly snapshot (after parameterize, weight change, or re-edit restore) — not during per-vertex drag, so other vertices stay fixed.

Vertex drag while transform is active: computes the inverse transform of the mouse UV via `InverseTransformUV()`, stores it in `uvBaseUVs[draggingVertIdx]`, then calls `ApplyUVTransform()`. In non-Custom mode also syncs `uvBaseUVs` for all interior vertices after each interior re-solve.

*Weight radio buttons:* MeanValue · Uniform · Cotangent · Custom. Switching re-parameterizes and re-snapshots `uvBaseUVs`; recomputes centroid; does not auto-re-apply current transform (user must adjust a control to trigger it). Custom preserves current vertex positions unchanged.

*Confirm / Discard:* visible only after texture loaded. Confirm opens the Confirm Edit modal when re-editing, otherwise creates a new layer and packages current `UVEditInfo` for `ConfirmUV`.

**Discard modal** (fixed at `(1110, 700)`, 1.5× font):
Cancel (keeps workflow open) · Discard (calls `DiscardPendingUV`, resets all pending state including transform, closes workflow). If a re-edit was queued, starts it immediately after discard, restoring saved transform via `ReEditLayer`.

**Confirm Edit modal** (re-edit only, fixed at `(1110, 700)`):
Replace Layer i (calls `UpdateFrozenLayer(i, info)`) · Add as New (calls `ConfirmUV(info)`) · Cancel

**Transform state fields** (all in `ControlWindow`):

| Field | Purpose |
|---|---|
| `uvBaseUVs` | Pre-transform UV snapshot; source of truth for `ApplyUVTransform` |
| `uvCentroid` | Cached centroid of `uvBaseUVs`; fixed during drag |
| `uvRotationDeg`, `uvTranslation`, `uvScale`, `uvFlipH`, `uvFlipV` | Current transform parameters |

**Private helpers:**

| Method | Purpose |
|---|---|
| `RecomputeUVCentroid()` | Recomputes `uvCentroid` from `uvBaseUVs`; call after each full re-snapshot |
| `ApplyUVTransform()` | Applies current transform to every vertex in `uvBaseUVs` via `MoveUVVertex` |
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

---

## Component → Specs (oldest → newest)

| Component | Specs |
|-----------|-------|
| `App` | `2026-05-07-texture-workflow-ux` |
| `Camera` | *(foundational, no spec)* |
| `TriMesh` | `2026-05-04-phase2-design` → `2026-05-07-frozen-layer-v2-design` → `2026-05-09-two-pass-blend-design` |
| `Selector` | `2026-05-04-phase2-design` |
| `UVMapper` | `2026-05-04-phase2-design` |
| `UVPatchStore` | `2026-05-04-phase2-design` → `2026-05-07-frozen-layer-v2-design` → `2026-05-12-uv-transform-controls` |
| `MainScene` | `2026-05-04-phase2-design` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2-design` → `2026-05-09-two-pass-blend-design` → `2026-05-09-uv-vertex-drag` → `2026-05-12-uv-transform-controls` |
| `ControlWindow` | `2026-05-04-phase2-design` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2-design` → `2026-05-09-two-pass-blend-design` → `2026-05-09-uv-vertex-drag` → `2026-05-09-uv-weight-custom-mode` → `2026-05-10-uv-canvas-zoom` → `2026-05-12-uv-transform-controls` |

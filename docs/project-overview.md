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

**Rendering order** (all within `glPolygonOffset` block):
1. Phong solid — base depth
2. FrozenLayers at offset `(-1, -1)`, drawn index 0 → n-1 with `GL_LEQUAL` — highest index renders on top
3. Pending UV at offset `(-2, -2)` — always above all frozen layers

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
3. **`SolveInterior`** — builds a sparse linear system (one row per interior vertex) and solves `A·u = b_u`, `A·v = b_v` with `Eigen::SparseLU`.

Weighting methods (`UVMapper::Weight`):

| Weight | Formula |
|---|---|
| `Uniform` | `w_ij = 1 / deg(i)` |
| `Cotangent` | `w_ij = (cot α + cot β) / 2`, clamped to ±10 |
| `MeanValue` | `w_ij = (tan(θ/2) + tan(φ/2)) / |e_ij|`; θ, φ are angles **at vertex i** |

All rows are normalised to sum to 1. Returns `Result{ uvs, valid }`.

---

### `UVPatchStore` — `src/Component/UVPatchStore.h/.cpp`
JSON serialisation for UV layers. Each `LayerData` holds `uvs` (vertex index → UV), `texturePath`, and `faceSet` (face indices selected when UV was computed). Supports a multi-layer format with backward compatibility for the single-patch legacy format.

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

**UV workflow actions:**

| Method | Behaviour |
|---|---|
| `Parameterize(weight)` | Runs `UVMapper::Compute` on selected faces, uploads result to `sVBOuv` with faceSet filter |
| `ConfirmUV()` | Moves pending UV → new frozen layer; stores `LayerData` with faceSet; clears pending state |
| `ReEditLayer(i)` | Copies layer i data into pending state; reloads texture; restores multiselect from faceSet; hides layer i; sets `pendingSourceIndex = i` |
| `UpdateFrozenLayer(i)` | Writes current pending UV/texture/faceSet back to frozen layer i; makes it visible; clears pending state |
| `MoveFrozenLayer(from, to)` | Reorders both `frozenLayerInfos` and `mesh->MoveFrozenLayer` |
| `SetFrozenLayerVisible(index, visible)` | Delegates to `TriMesh` |
| `DiscardPendingUV()` | Restores visibility of `pendingSourceIndex` layer if re-editing; clears pending UV/texture |
| `LoadTexture()` | Opens file dialog, uploads image (forced RGBA), deletes previous pending texture, returns `GLuint` |
| `SaveUVPatch()` / `LoadUVPatch()` | Delegates to `UVPatchStore`; load also re-uploads GL textures |
| `ClearUVs()` | Clears all frozen layers and pending state |
| `LoadModel()` | Opens file dialog, reloads mesh, resets all UV state |

**State fields:** `pendingSourceIndex` (-1 = new layer, ≥0 = re-editing layer i) · `renderMode` (Opaque/Blend) · `frozenLayerInfos` · `pendingUV` · `currentTexturePath`.

---

### `ControlWindow` — `src/Window/ControlWindow.h/.cpp`
ImGui UI. Fixed position at `(100, 90)`, `NoMove`. Two pages toggled by radio buttons at the top:

**Page 0 — Controls:**
Camera mode · Selection mode · Highlight colours · Load Model · UV Patches (Save/Load/Clear) · Render Mode (Opaque/Blend) · `+ New Texture` (disabled unless MultiSelect with ≥1 face selected)

**Page 1 — Layers:**
List of confirmed frozen layers, each with a `==` drag handle (drag-to-reorder) and `[Delete]` button. Clicking a layer row triggers re-edit (or queues it behind the Discard modal if a pending layer already exists). While a layer is being edited, a highlighted `[EDITING] <filename>` row appears at the bottom (not draggable, no Delete). Gap zones between rows are 16px tall for easy drop targeting.

**Texture Workflow window** (floating, fixed at `(1930, 80)`, `NoMove`, 1.5× font, opens on `+ New Texture` or re-edit):
- Canvas: dark grey until texture loaded; then texture background + green UV wireframe overlay
- Phases: empty → Load Texture → weight radio buttons (none pre-selected) → Confirm (disabled until weight chosen) / Discard
- `[X]` and Discard both trigger the Discard modal

**Discard modal** (fixed at `(1110, 700)`, 1.5× font):
Cancel (keeps workflow open) · Discard (calls `DiscardPendingUV`, resets all pending state, closes workflow). If a re-edit was queued, starts it immediately after discard.

**Confirm Edit modal** (re-edit only, fixed at `(1110, 700)`):
Replace Layer i · Add as New · Cancel

---

## TODO

### Weighted Alpha Blend（Two-Pass Rendering）

**動機：** UV 參數化在 patch 邊緣容易產生失真，實務上會讓多個 patch 在邊緣重疊以彌補。重疊區域應將各層貢獻均攤（alpha = 1/N），非重疊區域 alpha = 1.0。

**為何 per-face / per-vertex 方法是錯的：**
- UV map 以頂點為單位，patch 邊界上的頂點同時屬於 selected 與 unselected face。
- Shader 的 `discard (texCoord.x < 0)` 讓覆蓋邊界落在 face 內部，不是整面的事。
- 因此 overlap count 是 per-fragment 的動態資訊，CPU 無法預先算出。

**正確做法：Two-Pass Rendering**

**Pass 1 — Count Pass：**
- 建立一個 FBO，附 `GL_R32I`（integer）texture，尺寸與視窗相同。
- 對所有 visible frozen layers 各渲染一次；covered fragment 對 count texture 執行 +1（integer additive blend 或 `imageAtomicAdd`）。
- 結果：每個螢幕像素記錄被幾層覆蓋。

**Pass 2 — Color Pass：**
- 正常渲染每個 frozen layer。
- Fragment shader 額外 sample count texture（`gl_FragCoord.xy`）。
- `alpha = 1.0 / float(count)`；count = 0 的 fragment 理論上已被 discard。

**涉及改動：** `TriMesh`（或 `MainScene`）管理 `countFBO` + `countTex`；新增 count pass shader；frozen layer shader 加 count texture uniform。

---

## Spec → Components

| Spec | Components touched |
|------|-------------------|
| [`2026-05-04-phase2-design.md`](superpowers/specs/2026-05-04-phase2-design.md) | `Selector` (MultiSelect mode), `UVMapper` (new), `UVPatchStore` (new), `TriMesh` (UV VBO + frozen layers), `MainScene` (UV workflow methods), `ControlWindow` (UV UI) |
| [`2026-05-07-texture-workflow-ux.md`](superpowers/specs/2026-05-07-texture-workflow-ux.md) | `ControlWindow` (workflow window, page tabs, Discard modal), `MainScene` (`LoadTexture` return type, `DiscardPendingUV`, `GetCurrentTexturePath`), `App` (window maximise) |
| [`2026-05-07-frozen-layer-v2-design.md`](superpowers/specs/2026-05-07-frozen-layer-v2-design.md) | `UVPatchStore` (`faceSet` in `LayerData`), `TriMesh` (`FrozenLayer.visible`, `MoveFrozenLayer`, `UpdateFrozenLayer`, `RenderMode`, blend shader), `MainScene` (`ReEditLayer`, `UpdateFrozenLayer`, `MoveFrozenLayer`, `pendingSourceIndex`), `ControlWindow` (Layers page rewrite, re-edit flow, drag reorder, Confirm Edit modal) |

---

## Component → Specs (oldest → newest)

| Component | Specs |
|-----------|-------|
| `App` | `2026-05-07-texture-workflow-ux` |
| `Camera` | *(foundational, no spec)* |
| `TriMesh` | `2026-05-04-phase2-design` → `2026-05-07-frozen-layer-v2-design` |
| `Selector` | `2026-05-04-phase2-design` |
| `UVMapper` | `2026-05-04-phase2-design` |
| `UVPatchStore` | `2026-05-04-phase2-design` → `2026-05-07-frozen-layer-v2-design` |
| `MainScene` | `2026-05-04-phase2-design` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2-design` |
| `ControlWindow` | `2026-05-04-phase2-design` → `2026-05-07-texture-workflow-ux` → `2026-05-07-frozen-layer-v2-design` |

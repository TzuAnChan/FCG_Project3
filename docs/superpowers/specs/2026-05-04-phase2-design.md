# Quiz 8 Phase 2 — UV Parameterization & Texture Mapping Design

**Date:** 2026-05-04
**Scope:** Phase 2 (Quiz 8). Phase 1 (Quiz 7) is complete and merged as the base branch.
**Base framework:** `cg-gui-openmesh` (GLFW + GLEW + ImGui + OpenMesh + glm + Eigen)

---

## 1. Goals

1. Multi-face adjacent selection — grow a connected region of faces interactively
2. UV parameterization — flatten the selected region to 2D via a linear system
3. UV preview window — visualize the parameterization and switch weighting methods
4. Texture mapping — load an image and apply it to the mesh using computed UVs
5. Save / load UV patches as JSON; multiple patches union-merge onto the mesh

---

## 2. Architecture

```
App
└── MainScene
    ├── Camera
    ├── TriMesh*          ← extended: UV VBO + texture-capable shader
    ├── Selector*         ← extended: new MultiSelect mode
    ├── UVMapper*         ← new: parameterization computation
    ├── UVPatchStore*     ← new: global UV map + JSON save/load
    └── ControlWindow     ← extended: multi-select UI, UV preview window, texture loader
```

**New files:**

| File | Purpose |
|------|---------|
| `src/Component/UVMapper.h/.cpp` | Parameterization logic |
| `src/Component/UVPatchStore.h/.cpp` | Global UV map, patch merge, JSON I/O |
| `res/shaders/mesh_uv.vp/.fp` | UV-capable mesh shaders |
| `include/stb_image.h` | Image decoding (single header) |
| `vendor/tinyfiledialogs.h/.c` | System file dialog |

---

## 3. Multi-Face Adjacent Selection

### Selector changes

New mode: `Mode::MultiSelect`. Internal state added to `Selector`:

```cpp
std::unordered_set<int> selectedFaces;  // face indices
```

### Pick logic (MultiSelect mode)

```
hit = MollerTrumbore ray cast → nearest face

if selectedFaces is empty:
    add hit to selectedFaces

else if hit is already in selectedFaces:
    if selectedFaces.size() <= 2:
        remove hit
    else:
        tentatively remove hit
        BFS over remaining faces (adjacency within selectedFaces only)
        if all remaining faces reachable → remove hit
        else → reject (would create island)

else:  // hit not in selection
    if hit shares an edge with any face in selectedFaces:
        add hit
    else:
        reject (not adjacent)
```

### Adjacency definition

Two faces are adjacent if they share an edge (half-edge structure: `mesh->ff_begin(fh)`).

### Highlight

Draw only **boundary edges** of the selected region: edges where exactly one of the two incident faces is in `selectedFaces`. Interior edges are not drawn. Same orange color as Phase 1 face highlight.

---

## 4. UV Parameterization (UVMapper)

### Interface

```cpp
class UVMapper {
public:
    struct Result {
        std::unordered_map<int, glm::vec2> uvs;  // vertex idx → (u, v)
        bool valid = false;
    };

    enum class Weight { Uniform, Cotangent, MeanValue };

    Result Compute(const TriMesh* mesh,
                   const std::unordered_set<int>& faceSet,
                   Weight weight);
};
```

### Step 1 — Find ordered boundary

Collect all half-edges where the incident face is in `faceSet` but the opposite half-edge's face is **not** in `faceSet` (or is a boundary half-edge). These are the boundary half-edges of the region.

Walk them into an ordered loop using `to_vertex_handle()` consistently:
```
1. Pick any boundary half-edge as start h0
2. push h0.to_vertex_handle()
3. h = h0
4. loop:
     next_h = h.next()
     while next_h is not a boundary half-edge of the region:
         next_h = opposite(next_h).next()
     if next_h == h0: break
     push next_h.to_vertex_handle()
     h = next_h
```
Each iteration pushes the `to_vertex` of the current boundary half-edge, walking forward along the boundary direction.

Result: `vector<VertexHandle> boundary` ordered consistently (CCW when viewed from outside the mesh in standard OpenMesh convention).

If the region's boundary cannot be walked as a single closed loop (e.g., the selected faces form a region with a hole or multiple disconnected boundary components), `Compute` returns `Result{valid=false}`. The UI should display an error message.

### Step 2 — Map boundary to unit circle

Distribute boundary vertices by cumulative arc length:

```
total = sum of edge lengths around boundary
for each boundary vertex i:
    angle_i = 2π * (cumulative length to i) / total
    uv_i = (0.5 + 0.5·cos(angle_i), 0.5 + 0.5·sin(angle_i))
```

### Step 3 — Build linear system

Collect all interior vertices (in `faceSet` but not on boundary). For each interior vertex i, the constraint is:

```
uv_i = Σ_j  w_ij · uv_j    (j = one-ring neighbors of i within faceSet)
```

Rearranged: `Σ_j w_ij · uv_j - uv_i = 0` for neighbors j that are also interior;
boundary neighbor contributions move to the RHS.

Solve two independent systems `A·u = b_u` and `A·v = b_v` using `Eigen::SparseLU`.

All vertices that appear in `faceSet` triangles and are not boundary vertices are interior vertices and are included in the linear system.

### Weighting methods

**Uniform:**
```
w_ij = 1 / degree(i)
```

**Cotangent:**
```
w_ij = (cot α_ij + cot β_ij) / 2
```
where α, β are the angles opposite edge (i,j) in the two triangles sharing that edge.
Clamp to avoid degenerate triangles: `cot = clamp(cot, -10, 10)`.

**Mean-value:**
```
w_ij = (tan(θ_ij/2) + tan(φ_ij/2)) / |e_ij|
```
where θ, φ are the angles at vertex i in the two triangles sharing edge (i,j).

If edge (i,j) has only one incident face inside `faceSet` (i.e., j is a boundary vertex or the opposite face is outside the set), use only the single available angle: `w_ij = tan(θ_ij/2) / |e_ij|`. The same single-triangle rule applies to Cotangent weights: use only the available `cot α_ij` term.

All weights are normalized per row so they sum to 1.

---

## 5. UV Patch Store (UVPatchStore)

```cpp
class UVPatchStore {
public:
    void MergePatch(const std::unordered_map<int, glm::vec2>& patch);
    const std::unordered_map<int, glm::vec2>& GetAllUVs() const;
    void SavePatch(const std::unordered_map<int, glm::vec2>& patch,
                   const std::string& path);
    bool LoadAndMerge(const std::string& path);
    void Clear();
};
```

**Merge logic:** union with overwrite — new patch values overwrite existing entries for the same vertex index.

**JSON format:**
```json
{
  "patch": [
    {"vertex_idx": 42, "u": 0.31, "v": 0.72},
    {"vertex_idx": 17, "u": 0.50, "v": 0.50}
  ]
}
```

Use `nlohmann/json` single header placed at `vendor/json.hpp`.

---

## 6. Texture Rendering

### Shader extension

New shader pair `mesh_uv.vp/.fp`. Adds:

```glsl
// vertex
in vec2 aTexCoord;
out vec2 vTexCoord;

// fragment
uniform sampler2D uTex;
uniform bool uUseTexture;
fragColor = uUseTexture ? texture(uTex, vTexCoord) : vec4(vertexColor, 1.0);
```

Faces without UV data use `aTexCoord = (0, 0)` and `uUseTexture = false`.

### UV VBO

After Confirm, rebuild a per-vertex UV VBO for the mesh. Only vertices in the global UV map get real coordinates; all others get `(0, 0)`.

### UV VBO layout

The existing TriMesh VBO uses one entry per vertex (indexed draw). The UV VBO mirrors this exactly: `N` entries of `glm::vec2`, one per vertex handle index. Vertices without UV data receive `(0.0, 0.0)`. The UV VBO is bound to attribute location 2 (`layout(location=2) in vec2 aTexCoord`).

### Texture loading

```cpp
const char* filterPatterns[] = { "*.png", "*.jpg", "*.jpeg", "*.bmp", "*.tga" };
const char* path = tinyfd_openFileDialog("Load Texture", "", 5,
    filterPatterns, "Image files", 0);
if (!path) return;  // user cancelled
int w, h, ch;
unsigned char* data = stbi_load(path, &w, &h, &ch, 4);
glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
             GL_UNSIGNED_BYTE, data);
stbi_image_free(data);
```

---

## 7. UI

### ControlWindow additions

```
[ Selection Mode ]
  ● Face  ○ Vertex  ○ MultiSelect

─────────────────────────────────
[ Parameterize ]    (active when ≥1 face selected in MultiSelect mode)

┌── UV Preview ─────────────────┐
│  [ImGui canvas — UV triangles] │
│  Weight: ●Uniform ○Cot ○MeanV  │
│  [Confirm]        [Discard]    │
└────────────────────────────────┘

─────────────────────────────────
[ Load Texture ]
[ Save UV Patch ]
[ Load UV Patch ]
[ Clear All UVs ]
```

**UV Preview canvas:** rendered with `ImGui::GetWindowDrawList()->AddTriangle()`.
Triangle vertices are UV coordinates mapped to canvas pixel space.

**Confirm:** merges computed UVs into `UVPatchStore`, rebuilds UV VBO, enables texture rendering.

**Discard:** clicking the button calls `ImGui::OpenPopup("DiscardUV?")`. Each frame, call `ImGui::BeginPopupModal("DiscardUV?")` — when open, show **Yes** (clears pending result, closes preview) and **No** (cancels) buttons.

**Weight switching:** re-runs `UVMapper::Compute()` synchronously on the UI thread and updates the preview. For Quiz 8 mesh sizes this is acceptable; no async handling required.

---

## 8. Data Flow

```
User selects faces (MultiSelect)
    ↓
[Parameterize] → UVMapper::Compute(faceSet, weight) → Result{uvs}
    ↓
UV Preview window shown (ImGui draw list)
User switches weight → re-Compute → update preview
    ↓
[Confirm] → UVPatchStore::MergePatch(result.uvs)
          → rebuild UV VBO on TriMesh
          → enable texture rendering
    ↓
[Load Texture] → tinyfiledialogs → stb_image → GL texture uploaded
```

---

## 9. Project 3 — Future Extensions (not implemented in Quiz 8)

### Interactive UV editing (drag vertices)

- UV preview canvas supports mouse picking: find nearest UV vertex to cursor
- Dragging updates that vertex's UV coordinate
- If the dragged vertex is an interior vertex: re-solve the linear system with the new fixed position
- If boundary vertex: update position, re-solve interior

### Patch Manager

- Each confirmed patch is stored with a name/timestamp
- UI lists all patches with checkboxes
- Active global UV map is computed as union of all checked patches (in order, later overwrites earlier)
- Patches can be renamed and deleted

---

## 10. Out of Scope (Quiz 8)

- Seam insertion (boundary is always the natural mesh boundary of the selected region)
- BVH acceleration for ray casting
- UV texture coordinate editing beyond weight method switching
- Multi-texture support

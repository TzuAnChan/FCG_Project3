# Phase 2 UV Parameterization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add multi-face adjacent selection, UV parameterization (Uniform/Cotangent/Mean-value), UV preview window, and texture mapping to the mesh viewer.

**Architecture:** Extend `Selector` with a `MultiSelect` mode owning a connected face set; new `UVMapper` class computes parameterization via Eigen sparse linear system; new `UVPatchStore` manages global UV map and JSON I/O; `TriMesh` gains a dynamic UV VBO and texture-capable shader.

**Tech Stack:** C++17, OpenMesh (half-edge traversal), Eigen (SparseLU), ImGui (draw list canvas + modal popup), tinyfiledialogs, stb_image, nlohmann/json, OpenGL 4.3

---

## Learning Approach

This is a guided university assignment. **Two execution modes apply depending on the task:**

### Socratic / Guided (Tasks 3, 4, 5 — UVMapper algorithm)
These tasks are the **learning core**. Do NOT implement them for the student.
Instead:
1. Explain the concept and algorithm in plain language
2. Provide pseudocode or skeleton (struct/function signatures only)
3. Ask the student to write the implementation
4. Review what the student writes — point out bugs without fixing them directly
5. Only provide complete code if the student is genuinely stuck after multiple attempts

### Direct Implementation (all other tasks)
Tasks 1, 2, 6, 7, 8, 9, 10 are framework plumbing, not learning objectives.
Implement these directly and completely, then show the student the result.

---

## Critical Implementation Note — TriMesh VBO Layout

`TriMesh::CreateBuffers()` builds a **flat unrolled** VBO: faces are iterated in order and each face contributes 3 consecutive `glm::vec3` entries (no index buffer). Draw call is `glDrawArrays(GL_TRIANGLES, 0, n_faces() * 3)`.

**All UV data must follow the same layout.** When building the UV VBO, iterate over faces in the same order as `CreateBuffers()` and look up `mesh->point(vertex_handle)` UV for each entry. Vertices not in the UV map get `(0, 0)`.

---

## File Map

**New files:**
| Path | Responsibility |
|------|---------------|
| `src/Component/UVMapper.h/.cpp` | Boundary detection, circle mapping, linear system, 3 weight methods |
| `src/Component/UVPatchStore.h/.cpp` | Global UV map, patch merge (union), JSON save/load |
| `res/shaders/mesh_uv.vp/.fp` | UV-capable Phong shader (extends DSPhong_Material) |
| `vendor/tinyfiledialogs.h` | System file dialog header |
| `vendor/tinyfiledialogs.c` | System file dialog implementation |
| `vendor/stb_image.h` | Single-header image decoder |
| `vendor/json.hpp` | nlohmann/json single header |

**Modified files:**
| Path | What changes |
|------|-------------|
| `src/Component/Selector.h/.cpp` | Add `Mode::MultiSelect`, `selectedFaces`, BFS connectivity check, boundary highlight |
| `src/Component/TriMesh.h/.cpp` | Add `sVBOuv`, `UpdateUVBuffer()`, `BindTexture()`, `SetUseTexture()`, UV shader |
| `src/Scene/MainScene.h/.cpp` | Add `UVMapper*`, `UVPatchStore*`, `GLuint texID`, `UVMapper::Result pendingUV` |
| `src/Window/ControlWindow.h/.cpp` | MultiSelect UI, UV preview canvas, weight switcher, Confirm/Discard modal, texture/patch buttons |
| `cg-gui/cg-gui.vcxproj` | Add new .cpp/.c files to build |

---

## Task 1: Add Vendor Dependencies

**Files:**
- Create: `vendor/tinyfiledialogs.h`, `vendor/tinyfiledialogs.c`
- Create: `vendor/stb_image.h`
- Create: `vendor/json.hpp`
- Modify: `cg-gui/cg-gui.vcxproj`

- [ ] Download `tinyfiledialogs.h` and `tinyfiledialogs.c` from https://sourceforge.net/projects/tinyfiledialogs/ and place in `vendor/`

- [ ] Download `stb_image.h` from https://github.com/nothings/stb and place in `vendor/`

- [ ] Download `json.hpp` (single header release) from https://github.com/nlohmann/json/releases and place in `vendor/`

- [ ] Add `vendor/tinyfiledialogs.c` to the Visual Studio project (right-click project → Add → Existing Item).

- [ ] Set `tinyfiledialogs.c` to compile as C (not C++): right-click the file in Solution Explorer → Properties → C/C++ → Advanced → **Compile As → Compile as C Code (/TC)**. Without this, MSVC will fail on C-only syntax.

- [ ] Add `vendor/` to the include path: project Properties → C/C++ → Additional Include Directories → add `$(SolutionDir)..\vendor`. After this, use `#include <tinyfiledialogs.h>`, `#include <stb_image.h>`, `#include <json.hpp>` (without the `vendor/` prefix).

- [ ] Build the project. Expected: compiles cleanly (tinyfiledialogs.c may warn about deprecated Win32 APIs — acceptable).

- [ ] Commit:
```
git add vendor/ cg-gui/cg-gui.vcxproj
git commit -m "chore: add tinyfiledialogs, stb_image, nlohmann/json vendors"
```

---

## Task 2: Selector — MultiSelect Mode

**Files:**
- Modify: `src/Component/Selector.h`
- Modify: `src/Component/Selector.cpp`

### 2a — Declare MultiSelect state

- [ ] In `Selector.h`, add `Mode::MultiSelect` to the enum and add private members:
```cpp
std::unordered_set<int> selectedFaces;  // face indices (MultiSelect mode)
```
Add `#include <unordered_set>`.

Add public accessors:
```cpp
const std::unordered_set<int>& GetSelectedFaces() const { return selectedFaces; }
void ClearMultiSelect() { selectedFaces.clear(); RebuildHighlightBuffers(); }
```

### 2b — Pick logic for MultiSelect

- [ ] In `Selector::Pick()`, add a branch for `Mode::MultiSelect` after the existing single-select branches. Implement the following logic:

```
hit = result of existing MollerTrumbore ray cast (reuse existing code)
if no hit: return false

hitIdx = hit.idx()

if selectedFaces.empty():
    selectedFaces.insert(hitIdx)

else if selectedFaces.contains(hitIdx):
    if selectedFaces.size() <= 2:
        selectedFaces.erase(hitIdx)
    else:
        selectedFaces.erase(hitIdx)
        if !IsFaceSetConnected(selectedFaces):
            selectedFaces.insert(hitIdx)   // reject — restore

else:  // hitIdx not in selection
    if IsAdjacentToSelection(hitIdx):
        selectedFaces.insert(hitIdx)
    // else: not adjacent, silently ignore

RebuildHighlightBuffers()
return true
```

### 2c — Connectivity and adjacency helpers

- [ ] Implement `bool IsFaceSetConnected(const std::unordered_set<int>& faces)` using BFS:
  - Start from `*faces.begin()`
  - Expand to face-face neighbors (use `mesh->ff_begin(fh)`) that are also in `faces`
  - Return `visited.size() == faces.size()`

- [ ] Implement `bool IsAdjacentToSelection(int faceIdx)`:
  - For each neighbor of `faceIdx` via `mesh->ff_begin(fh)`, check if neighbor is in `selectedFaces`
  - Return true if any neighbor found

### 2d — Boundary edge highlight + RebuildHighlightBuffers guard

- [ ] At the top of `RebuildHighlightBuffers()`, add mode-dispatch guards to prevent dereferencing invalid handles:

```cpp
void Selector::RebuildHighlightBuffers() {
    if (mode == Mode::MultiSelect) {
        // Build boundary lines for multi-select; do NOT fall through to face/vert logic
        std::vector<glm::vec3> lines;
        for (int fi : selectedFaces) {
            FaceHandle fh = mesh->face_handle(fi);
            for (auto heh = mesh->fh_begin(fh); heh != mesh->fh_end(fh); ++heh) {
                FaceHandle opp = mesh->opposite_face_handle(*heh);
                if (!opp.is_valid() || selectedFaces.find(opp.idx()) == selectedFaces.end()) {
                    lines.push_back(/* from_vertex position */);
                    lines.push_back(/* to_vertex position   */);
                }
            }
        }
        multiSelectLineCount = (int)lines.size();
        glBindBuffer(GL_ARRAY_BUFFER, faceVBO);
        glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(glm::vec3),
                     lines.empty() ? nullptr : lines.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return;  // ← must return here; selectedFace is invalid in MultiSelect mode
    }
    if (!selectedFace.is_valid()) return;  // guard for empty single-select
    // ... existing face/vertex highlight logic unchanged ...
}
```

Use `glmVec(mesh->point(...))` (existing helper) for position conversion.
Store line count as new member `int multiSelectLineCount = 0`.

- [ ] In `Render()`, add a MultiSelect branch **before** the existing `selectedFace.is_valid()` check:

```cpp
if (mode == Mode::MultiSelect && multiSelectLineCount > 0) {
    // ... set uniforms, bind faceVAO, draw ...
    glDrawArrays(GL_LINES, 0, multiSelectLineCount);
    // return or use else-if to skip single-select face highlight
}
```

Use `else if (selectedFace.is_valid())` for the existing face highlight to ensure MultiSelect and single-select paths are mutually exclusive.

### 2e — SetMode reset

- [ ] When switching modes in `SetMode()`, clear mode-specific state:

```cpp
void Selector::SetMode(Mode m) {
    mode = m;
    selectedVertex = VertexHandle();
    selectedFace   = FaceHandle();      // ← must clear to prevent stale highlight
    selectedFaces.clear();
    multiSelectLineCount = 0;
    RebuildHighlightBuffers();
}
```

- [ ] Build and run. Test: switch to MultiSelect, click faces one by one, verify orange boundary outline grows. Click a selected face — verify it deselects only if connectivity preserved.

- [ ] Commit:
```
git add src/Component/Selector.h src/Component/Selector.cpp
git commit -m "feat: add MultiSelect mode to Selector with connectivity constraint"
```

---

## Task 3: UVMapper — Boundary Detection

**Files:**
- Create: `src/Component/UVMapper.h`
- Create: `src/Component/UVMapper.cpp`

### 3a — Header skeleton

- [ ] Create `src/Component/UVMapper.h`:

```cpp
#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <Component/TriMesh.h>

namespace CG {
    class UVMapper {
    public:
        enum class Weight { Uniform, Cotangent, MeanValue };

        struct Result {
            std::unordered_map<int, glm::vec2> uvs;  // vertex idx → (u,v)
            bool valid = false;
        };

        Result Compute(const TriMesh* mesh,
                       const std::unordered_set<int>& faceSet,
                       Weight weight);

    private:
        // Returns ordered boundary vertex handles (CCW), or empty if not single loop
        std::vector<VertexHandle> FindBoundary(const TriMesh* mesh,
                                               const std::unordered_set<int>& faceSet);

        void MapBoundaryToCircle(const TriMesh* mesh,
                                 const std::vector<VertexHandle>& boundary,
                                 std::unordered_map<int, glm::vec2>& uvOut);

        bool SolveInterior(const TriMesh* mesh,
                           const std::unordered_set<int>& faceSet,
                           const std::unordered_map<int, glm::vec2>& boundaryUVs,
                           Weight weight,
                           std::unordered_map<int, glm::vec2>& uvOut);

        float CotWeight(const TriMesh* mesh, VertexHandle vi, VertexHandle vj,
                        const std::unordered_set<int>& faceSet);
        float MeanValueWeight(const TriMesh* mesh, VertexHandle vi, VertexHandle vj,
                              const std::unordered_set<int>& faceSet);

        glm::vec3 ToGlm(const TriMesh::Point& p) {
            return glm::vec3((float)p[0], (float)p[1], (float)p[2]);
        }
    };
}
```

### 3b — FindBoundary implementation

- [ ] Implement `FindBoundary()` in `UVMapper.cpp` using the half-edge walk from the spec:

```
Collect all half-edges h where:
  face_handle(h) is in faceSet AND
  (opposite face is NOT in faceSet OR opposite is boundary)

Pick h0 = first such half-edge
boundary.push_back(to_vertex_handle(h0))
h = h0
maxIter = boundaryHalfEdges.size()  // safety limit
iter = 0
loop:
    next_h = next_halfedge_handle(h)
    while next_h is not in boundaryHalfEdges:
        next_h = next_halfedge_handle(opposite_halfedge_handle(next_h))
    if next_h == h0: break
    if ++iter > maxIter: return {}  // safety: not a single loop
    boundary.push_back(to_vertex_handle(next_h))
    h = next_h

If boundary.size() != boundaryHalfEdges.size():
    return {}  // multiple loops detected
```

OpenMesh API:
- `mesh->next_halfedge_handle(heh)`
- `mesh->opposite_halfedge_handle(heh)`
- `mesh->face_handle(heh)` — returns invalid handle for mesh boundary half-edges
- `mesh->to_vertex_handle(heh)`

- [ ] Build. The code won't be callable yet, but it should compile.

- [ ] Commit:
```
git add src/Component/UVMapper.h src/Component/UVMapper.cpp
git commit -m "feat: add UVMapper skeleton with boundary detection"
```

---

## Task 4: UVMapper — Circle Mapping + Uniform Linear System

**Files:**
- Modify: `src/Component/UVMapper.cpp`

### 4a — MapBoundaryToCircle

- [ ] Implement `MapBoundaryToCircle()`:
```cpp
// Compute cumulative arc length (do NOT accumulate into total inside the loop)
std::vector<float> cumLen(boundary.size(), 0.0f);
for (int i = 1; i < (int)boundary.size(); ++i) {
    glm::vec3 a = ToGlm(mesh->point(boundary[i-1]));
    glm::vec3 b = ToGlm(mesh->point(boundary[i]));
    cumLen[i] = cumLen[i-1] + glm::length(b - a);
}
// Total = last cumLen entry + closing edge (boundary.back() → boundary[0])
float lastEdge = glm::length(ToGlm(mesh->point(boundary.back()))
                             - ToGlm(mesh->point(boundary[0])));
float total = cumLen.back() + lastEdge;

// Map to circle
for (int i = 0; i < (int)boundary.size(); ++i) {
    float angle = 2.0f * glm::pi<float>() * cumLen[i] / total;
    uvOut[boundary[i].idx()] = glm::vec2(0.5f + 0.5f * cos(angle),
                                          0.5f + 0.5f * sin(angle));
}
```

### 4b — Uniform SolveInterior

- [ ] Add `#include <Eigen/Sparse>` and `#include <Eigen/SparseLU>` in UVMapper.cpp.

- [ ] Implement `SolveInterior()` with Uniform weights:

```
1. Collect interior vertices: all vertices in faceSet triangles that are NOT in boundaryUVs
2. Assign each interior vertex a row index 0..N-1 (use a map<int,int> vertToRow)
3. Build Eigen::SparseMatrix<double> A(N, N)
4. Build Eigen::VectorXd bu(N), bv(N)  initialized to 0

For each interior vertex vi (row r):
    neighbors = one-ring vertices reachable via faceSet faces only
                (walk fh_begin(vi), check if face is in faceSet)
    degree = neighbors.size()
    A(r, r) = 1.0
    for each neighbor vj:
        w = 1.0 / degree
        if vj is interior (in vertToRow):
            A(r, vertToRow[vj]) -= w
        else (vj is boundary):
            bu(r) += w * boundaryUVs[vj.idx()].x
            bv(r) += w * boundaryUVs[vj.idx()].y

5. Eigen::SparseLU<Eigen::SparseMatrix<double>> solver
   solver.compute(A)
   if solver.info() != Eigen::Success: return false
   VectorXd u = solver.solve(bu)
   VectorXd v = solver.solve(bv)

6. Write results: for each interior vertex vi at row r:
       uvOut[vi.idx()] = glm::vec2((float)u(r), (float)v(r))
```

- [ ] Implement `Compute()` to call all three steps in sequence and return `Result`.

### 4c — Wire up to MainScene (minimal)

- [ ] In `MainScene.h`, add:
```cpp
#include <Component/UVMapper.h>
UVMapper* uvMapper = nullptr;
UVMapper::Result pendingUV;
```

- [ ] In `MainScene::LoadScene()`, add `uvMapper = new UVMapper();`

- [ ] Add a public method:
```cpp
void Parameterize(UVMapper::Weight w) {
    auto& faces = selector->GetSelectedFaces();
    if (faces.empty()) return;
    pendingUV = uvMapper->Compute(mesh, faces, w);
}
UVMapper::Result& GetPendingUV() { return pendingUV; }
```

- [ ] Build and fix any compilation errors.

- [ ] Commit:
```
git add src/Component/UVMapper.cpp src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: implement UVMapper with Uniform weights and circle boundary"
```

---

## Task 5: UVMapper — Cotangent and Mean-value Weights

**Files:**
- Modify: `src/Component/UVMapper.cpp`

### 5a — CotWeight helper

- [ ] Implement `CotWeight(mesh, vi, vj, faceSet)`:
  - Find the (at most 2) faces in `faceSet` that contain both vi and vj
  - For each such face, find the vertex vk opposite to edge (vi,vj)
  - Compute `cot(angle at vk)` = `dot(vk→vi, vk→vj) / cross(vk→vi, vk→vj).length()`
  - Clamp each cot to [-10, 10]
  - Sum the available cot values (1 or 2 triangles)
  - Return the sum (normalization happens in SolveInterior)

### 5b — MeanValueWeight helper

- [ ] Implement `MeanValueWeight(mesh, vi, vj, faceSet)`:
  - Find the (at most 2) faces in `faceSet` containing both vi and vj
  - For each face, compute angle θ at vertex vi in that triangle using `acos(dot(normalize(vj-vi), normalize(vk-vi)))`
  - Accumulate `tan(θ/2)` for available triangles
  - Divide by `glm::length(ToGlm(mesh->point(vj)) - ToGlm(mesh->point(vi)))`
  - Return result (normalization in SolveInterior)

### 5c — Integrate into SolveInterior

- [ ] Replace the hardcoded Uniform weight in `SolveInterior()` with a switch:
```cpp
float w_raw = 0;
switch (weight) {
    case Weight::Uniform:   w_raw = 1.0f; break;
    case Weight::Cotangent: w_raw = CotWeight(mesh, vi, vj, faceSet); break;
    case Weight::MeanValue: w_raw = MeanValueWeight(mesh, vi, vj, faceSet); break;
}
```
Accumulate raw weights per row, then normalize row by dividing by row sum.
If row sum ≤ 1e-8f: return false (degenerate).

- [ ] Build and run. Test by temporarily hardcoding a call to `Parameterize()` in `MainScene::Update()` and printing `pendingUV.valid` to console.

- [ ] Commit:
```
git add src/Component/UVMapper.cpp
git commit -m "feat: add Cotangent and Mean-value weighting to UVMapper"
```

---

## Task 6: UVPatchStore

**Files:**
- Create: `src/Component/UVPatchStore.h`
- Create: `src/Component/UVPatchStore.cpp`

### 6a — Header

- [ ] Create `src/Component/UVPatchStore.h`:

```cpp
#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <string>

namespace CG {
    class UVPatchStore {
    public:
        void MergePatch(const std::unordered_map<int, glm::vec2>& patch);
        const std::unordered_map<int, glm::vec2>& GetAllUVs() const { return uvMap; }
        bool SavePatch(const std::unordered_map<int, glm::vec2>& patch,
                       const std::string& path);
        bool LoadAndMerge(const std::string& path);
        void Clear();

    private:
        std::unordered_map<int, glm::vec2> uvMap;
    };
}
```

### 6b — Implementation

- [ ] In `UVPatchStore.cpp`, implement `MergePatch()` (simple insert/overwrite loop) and `Clear()`.

- [ ] Implement `SavePatch()` using `nlohmann::json`:
```cpp
#include <json.hpp>
#include <fstream>
using json = nlohmann::json;

bool UVPatchStore::SavePatch(const std::unordered_map<int, glm::vec2>& patch,
                              const std::string& path) {
    json j;
    json arr = json::array();
    for (auto& [idx, uv] : patch)
        arr.push_back({{"vertex_idx", idx}, {"u", uv.x}, {"v", uv.y}});
    j["patch"] = arr;
    std::ofstream f(path);
    if (!f) return false;
    f << j.dump(2);
    return true;
}
```

- [ ] Implement `LoadAndMerge()`: read JSON, parse array, call `MergePatch()`.

- [ ] Add `UVPatchStore* uvPatchStore` to `MainScene`, instantiate in `LoadScene()`, expose `GetUVPatchStore()`.

- [ ] Build cleanly.

- [ ] Commit:
```
git add src/Component/UVPatchStore.h src/Component/UVPatchStore.cpp src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: add UVPatchStore with JSON save/load"
```

---

## Task 7: TriMesh UV VBO + Texture Shader

**Files:**
- Modify: `src/Component/TriMesh.h`
- Modify: `src/Component/TriMesh.cpp`
- Create: `res/shaders/mesh_uv.vp`
- Create: `res/shaders/mesh_uv.fp`

### 7a — UV shader pair

- [ ] Create `res/shaders/mesh_uv.vp` (extends DSPhong_Material.vp with UV at location 2):

```glsl
#version 430

layout(location = 0) in vec3 vPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 aTexCoord;

vec3 vLightPosition = vec3(0, 10, 50);

uniform MatVP {
    mat4 View;
    mat4 Projection;
};
uniform mat4 Model;

out vec3 vVaryingNormal;
out vec3 vVaryingLightDir;
out vec2 vTexCoord;

void main(void) {
    mat4 MVP = Projection * View * Model;
    mat4 MV  = View * Model;
    mat3 normalMatrix = mat3(MV);
    vVaryingNormal   = normalMatrix * vertexNormal;
    vec4 vPos4       = MV * vec4(vPosition, 1);
    vec3 vPos3       = vPos4.xyz / vPos4.w;
    vVaryingLightDir = normalize(vLightPosition - vPos3);
    vTexCoord        = aTexCoord;
    gl_Position      = MVP * vec4(vPosition, 1);
}
```

- [ ] Create `res/shaders/mesh_uv.fp` (blends texture with Phong):

```glsl
#version 430

in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;
in vec2 vTexCoord;

uniform sampler2D uTex;
uniform bool uUseTexture;

struct MaterialBlock {
    vec3 Ka;
    vec3 Kd;
    vec3 Ks;
};
uniform MaterialBlock Material;

out vec4 fragColor;

void main(void) {
    vec3 n = normalize(vVaryingNormal);
    vec3 l = normalize(vVaryingLightDir);
    vec3 r = reflect(-l, n);
    float diff = max(dot(n, l), 0.0);
    float spec = pow(max(dot(r, normalize(-vVaryingLightDir)), 0.0), 32.0);
    vec3 baseColor = uUseTexture ? texture(uTex, vTexCoord).rgb : Material.Kd;
    vec3 color = Material.Ka + diff * baseColor + spec * Material.Ks;
    fragColor = vec4(color, 1.0);
}
```

### 7b — TriMesh UV VBO

- [ ] In `TriMesh.h`, add private members:
```cpp
GLuint sVBOuv = 0;
GLuint programUV = 0;
GLuint uvTexID = 0;
bool   useTexture = false;
// uniform locations for UV shader
GLuint uvMatVPID, uvModelID, uvKaID, uvKdID, uvKsID, uvTexLoc, uvUseTex;
```

Add public methods:
```cpp
void UpdateUVBuffer(const std::unordered_map<int, glm::vec2>& uvs);
void BindTexture(GLuint texID);
void SetUseTexture(bool use);
```

- [ ] In `TriMesh::CreateBuffers()`, after building `sVAO`, add the UV shader and a zeroed UV VBO:

```cpp
// UV shader
ShaderInfo shadersUV[] = {
    { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv.vp" },
    { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv.fp" },
    { GL_NONE, NULL } };
programUV = LoadShaders(shadersUV);
glUseProgram(programUV);
uvMatVPID = glGetUniformBlockIndex(programUV, "MatVP");
uvModelID = glGetUniformLocation(programUV, "Model");
uvKaID    = glGetUniformLocation(programUV, "Material.Ka");
uvKdID    = glGetUniformLocation(programUV, "Material.Kd");
uvKsID    = glGetUniformLocation(programUV, "Material.Ks");
uvTexLoc  = glGetUniformLocation(programUV, "uTex");
uvUseTex  = glGetUniformLocation(programUV, "uUseTexture");

// Zero UV VBO (same length as position VBO)
int numVerts = this->n_faces() * 3;
std::vector<glm::vec2> zeroUVs(numVerts, glm::vec2(0.0f));
glBindVertexArray(sVAO);
glGenBuffers(1, &sVBOuv);
glBindBuffer(GL_ARRAY_BUFFER, sVBOuv);
glBufferData(GL_ARRAY_BUFFER, numVerts * sizeof(glm::vec2),
             zeroUVs.data(), GL_DYNAMIC_DRAW);
glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
glEnableVertexAttribArray(2);
glBindBuffer(GL_ARRAY_BUFFER, 0);
glBindVertexArray(0);
```

- [ ] Implement `UpdateUVBuffer()` — **must mirror the triangle-fan expansion in `CreateBuffers()` exactly**, not just cfv iteration:

```cpp
void TriMesh::UpdateUVBuffer(const std::unordered_map<int, glm::vec2>& uvs) {
    std::vector<glm::vec2> data;
    for (FaceHandle f : this->faces()) {
        auto it = cfv_ccwbegin(f);
        VertexHandle first = *it; ++it;
        uint face_triangles = this->valence(f) - 2;
        for (uint j = 0; j < face_triangles; ++j) {
            auto lookup = [&](VertexHandle vh) {
                auto found = uvs.find(vh.idx());
                return found != uvs.end() ? found->second : glm::vec2(0.0f);
            };
            data.push_back(lookup(first));
            data.push_back(lookup(*it)); ++it;
            data.push_back(lookup(*it));
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, sVBOuv);
    glBufferSubData(GL_ARRAY_BUFFER, 0, data.size() * sizeof(glm::vec2), data.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
```

- [ ] Implement `BindTexture(GLuint texID)` — stores texID; `SetUseTexture(bool)` — stores flag.

- [ ] In `TriMesh::Render()`, replace the solid rendering section to use `programUV` instead of `programPhong` (they use the same UBO, so binding is compatible). Pass `useTexture` and bind texture if active:

```cpp
glUseProgram(programUV);
glBindVertexArray(sVAO);
glUniformMatrix4fv(uvModelID, 1, GL_FALSE, &model[0][0]);
glUniform3fv(uvKaID, 1, &colorAmbient[0]);
glUniform3fv(uvKdID, 1, &colorDiffuse[0]);
glUniform3fv(uvKsID, 1, &colorSpecular[0]);
glUniform1i(uvUseTex, useTexture ? 1 : 0);
if (useTexture && uvTexID != 0) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, uvTexID);
    glUniform1i(uvTexLoc, 0);
}
// programUV reuses sUBO (already bound to binding point 0 in CreateBuffers)
// Just update the data and rebind to ensure programUV sees it
glBindBuffer(GL_UNIFORM_BUFFER, sUBO);
glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
glBindBuffer(GL_UNIFORM_BUFFER, 0);
glUniformBlockBinding(programUV, uvMatVPID, 0);  // binding point 0 = sUBO
glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
```

- [ ] Build and run. The mesh should render identically to before (UV all zeroes, useTexture false).

- [ ] Commit:
```
git add res/shaders/mesh_uv.vp res/shaders/mesh_uv.fp src/Component/TriMesh.h src/Component/TriMesh.cpp
git commit -m "feat: add UV VBO and texture-capable shader to TriMesh"
```

---

## Task 8: MainScene — Confirm, Texture Load, Patch Save/Load

**Files:**
- Modify: `src/Scene/MainScene.h`
- Modify: `src/Scene/MainScene.cpp`

- [ ] Add to `MainScene.h`:
```cpp
#include <Component/UVPatchStore.h>
UVPatchStore* uvPatchStore = nullptr;
GLuint        texID        = 0;
```

- [ ] In `LoadScene()`, add `uvPatchStore = new UVPatchStore();`

- [ ] Add public methods to `MainScene`:

```cpp
// Called from ControlWindow Confirm button
void ConfirmUV() {
    if (!pendingUV.valid) return;
    uvPatchStore->MergePatch(pendingUV.uvs);
    mesh->UpdateUVBuffer(uvPatchStore->GetAllUVs());
}

// Called from ControlWindow Load Texture button
void LoadTexture(const std::string& path) {
    int w, h, ch;
    // #define STB_IMAGE_IMPLEMENTATION must appear in exactly one .cpp
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
    if (!data) return;
    if (texID == 0) glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    stbi_image_free(data);
    mesh->BindTexture(texID);
    mesh->SetUseTexture(true);
}

void SaveUVPatch(const std::string& path) {
    // Always save the global merged UV map (not just the pending patch)
    uvPatchStore->SavePatch(uvPatchStore->GetAllUVs(), path);
}
void LoadUVPatch(const std::string& path) {
    uvPatchStore->LoadAndMerge(path);
    mesh->UpdateUVBuffer(uvPatchStore->GetAllUVs());
}
void ClearUVs() {
    uvPatchStore->Clear();
    mesh->UpdateUVBuffer({});
    mesh->SetUseTexture(false);
}

const UVMapper::Result& GetPendingUV() const { return pendingUV; }
UVPatchStore* GetUVPatchStore() { return uvPatchStore; }
```

- [ ] Add `#define STB_IMAGE_IMPLEMENTATION` before `#include <vendor/stb_image.h>` in `MainScene.cpp` (only this one .cpp file).

- [ ] Build cleanly.

- [ ] Commit:
```
git add src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: wire Confirm, LoadTexture, SaveUVPatch into MainScene"
```

---

## Task 9: ControlWindow UI

**Files:**
- Modify: `src/Window/ControlWindow.h`
- Modify: `src/Window/ControlWindow.cpp`

### 9a — State variables

- [ ] In `ControlWindow.h`, add:
```cpp
#include <Component/UVMapper.h>
bool showUVPreview = false;
UVMapper::Weight currentWeight = UVMapper::Weight::Uniform;
bool discardPending = false;
```

### 9b — MultiSelect RadioButton

- [ ] In `Display()`, extend the Selection Mode RadioButton to include `MultiSelect`:
```cpp
int mode = (int)selector->GetMode();
if (ImGui::RadioButton("Face",        &mode, 0)) selector->SetMode(Selector::Mode::Face);
ImGui::SameLine();
if (ImGui::RadioButton("Vertex",      &mode, 1)) selector->SetMode(Selector::Mode::Vertex);
ImGui::SameLine();
if (ImGui::RadioButton("Multi-Face",  &mode, 2)) selector->SetMode(Selector::Mode::MultiSelect);
```

### 9c — Parameterize button + UV preview

- [ ] Add after the selection mode block:
```cpp
ImGui::Separator();
if (selector->GetMode() == Selector::Mode::MultiSelect) {
    bool hasSelection = !selector->GetSelectedFaces().empty();
    if (!hasSelection) ImGui::BeginDisabled();
    if (ImGui::Button("Parameterize")) {
        targetScene->Parameterize(currentWeight);
        showUVPreview = targetScene->GetPendingUV().valid;
    }
    if (!hasSelection) ImGui::EndDisabled();
}
```

### 9d — UV preview canvas

- [ ] After the Parameterize button, add:
```cpp
if (showUVPreview && targetScene->GetPendingUV().valid) {
    ImGui::Separator();
    ImGui::Text("UV Preview");

    // Weight selector
    int w = (int)currentWeight;
    bool changed = false;
    changed |= ImGui::RadioButton("Uniform",   &w, 0); ImGui::SameLine();
    changed |= ImGui::RadioButton("Cotangent", &w, 1); ImGui::SameLine();
    changed |= ImGui::RadioButton("Mean-Val",  &w, 2);
    if (changed) {
        currentWeight = (UVMapper::Weight)w;
        targetScene->Parameterize(currentWeight);
    }

    // Canvas
    ImVec2 canvasSize(200, 200);
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("uv_canvas", canvasSize);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(canvasPos,
        ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
        IM_COL32(30, 30, 30, 255));

    // Draw UV triangles
    auto& uvs = targetScene->GetPendingUV().uvs;
    auto& faces = targetScene->GetSelector()->GetSelectedFaces();
    const TriMesh* mesh = targetScene->GetMesh();  // add GetMesh() accessor
    for (int fi : faces) {
        FaceHandle fh = mesh->face_handle(fi);
        glm::vec2 uvPts[3];
        int i = 0;
        for (auto vit = mesh->cfv_ccwbegin(fh); vit != mesh->cfv_ccwend(fh); ++vit, ++i) {
            auto it = uvs.find(vit->idx());
            uvPts[i] = it != uvs.end() ? it->second : glm::vec2(0.5f);
        }
        auto toCanvas = [&](glm::vec2 uv) {
            return ImVec2(canvasPos.x + uv.x * canvasSize.x,
                          canvasPos.y + (1.0f - uv.y) * canvasSize.y);
        };
        dl->AddTriangle(toCanvas(uvPts[0]), toCanvas(uvPts[1]), toCanvas(uvPts[2]),
                        IM_COL32(255, 165, 0, 200));
    }

    // Confirm / Discard
    if (ImGui::Button("Confirm")) {
        targetScene->ConfirmUV();
        showUVPreview = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Discard")) {
        ImGui::OpenPopup("DiscardUV?");
    }
    if (ImGui::BeginPopupModal("DiscardUV?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Discard UV result?");
        if (ImGui::Button("Yes")) { showUVPreview = false; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("No"))  { ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}
```

### 9e — Texture and patch buttons

- [ ] Add after the UV preview block:
```cpp
ImGui::Separator();
ImGui::Text("Texture & Patches");
if (ImGui::Button("Load Texture")) {
    const char* filters[] = { "*.png", "*.jpg", "*.jpeg", "*.bmp", "*.tga" };
    const char* path = tinyfd_openFileDialog("Load Texture", "", 5, filters, "Images", 0);
    if (path) targetScene->LoadTexture(path);
}
if (ImGui::Button("Save UV Patch")) {
    const char* path = tinyfd_saveFileDialog("Save UV Patch", "patch.json", 1,
        (const char*[]){ "*.json" }, "JSON");
    if (path) targetScene->SaveUVPatch(path);
}
if (ImGui::Button("Load UV Patch")) {
    const char* path = tinyfd_openFileDialog("Load UV Patch", "", 1,
        (const char*[]){ "*.json" }, "JSON", 0);
    if (path) targetScene->LoadUVPatch(path);
}
if (ImGui::Button("Clear All UVs")) {
    targetScene->ClearUVs();
    showUVPreview = false;
}
```

Add `#include <vendor/tinyfiledialogs.h>` to `ControlWindow.cpp`.

- [ ] Add `GetMesh()` accessor to `MainScene.h`:
```cpp
const TriMesh* GetMesh() const { return mesh; }
```

- [ ] Build and run. Verify the full flow: MultiSelect → Parameterize → UV preview → Confirm → Load Texture → texture visible on selected region.

- [ ] Commit:
```
git add src/Window/ControlWindow.h src/Window/ControlWindow.cpp src/Scene/MainScene.h
git commit -m "feat: add UV parameterization UI, preview canvas, texture/patch controls"
```

---

## Task 10: Integration Checklist

Run through the full flow and verify:

- [ ] MultiSelect: click to grow region, boundary outline draws correctly
- [ ] Cannot add non-adjacent face (click far away — no effect)
- [ ] Cannot deselect face that would create island
- [ ] Can deselect when ≤2 faces selected
- [ ] Parameterize with Uniform → UV preview shows valid triangulation
- [ ] Switch to Cotangent / Mean-value → preview updates
- [ ] Confirm → texture loads → selected region shows texture, rest shows normal Phong
- [ ] Multiple Confirm on different regions → both regions textured (union merge)
- [ ] Save UV Patch → JSON file written with correct format
- [ ] Load UV Patch → UVs merge back in, texture re-applies
- [ ] Clear All UVs → texture disappears, mesh reverts to Phong

- [ ] Final commit:
```
git add -A
git commit -m "feat: Phase 2 complete — UV parameterization and texture mapping"
```

---

## Project 3 — Future Extensions (not in this plan)

- **Interactive UV editing:** mouse picking in UV canvas, drag vertex updates UV, re-solve interior
- **Patch Manager:** list of named patches with checkboxes, union merge of selected patches

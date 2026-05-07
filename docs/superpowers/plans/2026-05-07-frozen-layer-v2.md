# Frozen Layer V2 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add re-edit, opaque/blend render modes, and drag-to-reorder to the frozen layer system.

**Architecture:** Six sequential tasks — data model first (LayerData, Selector, TriMesh), then scene logic (MainScene), then UI (ControlWindow). Each task ends with a build smoke test.

**Tech Stack:** C++17 · OpenGL 4.6 · GLFW · ImGui · OpenMesh · nlohmann/json

---

## File Map

| File | Change |
|------|--------|
| `src/Component/UVPatchStore.h` | add `faceSet` to `LayerData` |
| `src/Component/UVPatchStore.cpp` | serialise/deserialise `face_set` in JSON |
| `src/Component/Selector.h` | add `SetSelectedFaces` |
| `src/Component/Selector.cpp` | implement `SetSelectedFaces` |
| `src/Component/TriMesh.h` | add `visible` to `FrozenLayer`; add `RenderMode` enum; new methods; update `Render()` signature; add `frozenBlendModeID` |
| `src/Component/TriMesh.cpp` | implement new methods; update `Render()` and `CreateBuffers()` |
| `res/shaders/mesh_uv_frozen.fp` | add `uniform bool uBlendMode` |
| `src/Scene/MainScene.h` | add `renderMode`, `pendingSourceIndex`; new method declarations |
| `src/Scene/MainScene.cpp` | implement `ReEditLayer`, `UpdateFrozenLayer`, `MoveFrozenLayer`, `SetFrozenLayerVisible`; update `ConfirmUV`, `DiscardPendingUV`, `Render`, `LoadModel` |
| `src/Window/ControlWindow.h` | add `pendingSourceIndex`, `reEditTargetIndex`, `showConfirmEditModal` |
| `src/Window/ControlWindow.cpp` | full Layers page rewrite; Confirm modal variant; Render Mode toggle |

---

## Task 1: LayerData faceSet + JSON Serialisation

**Files:**
- Modify: `src/Component/UVPatchStore.h`
- Modify: `src/Component/UVPatchStore.cpp`
- Modify: `src/Scene/MainScene.cpp` (ConfirmUV only)

- [ ] **Step 1: Add `faceSet` to `LayerData`**

In `src/Component/UVPatchStore.h`, add the include and field:

```cpp
#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

namespace CG {
    class UVPatchStore {
    public:
        struct LayerData {
            std::unordered_map<int, glm::vec2> uvs;
            std::string texturePath;
            std::unordered_set<int> faceSet;   // faces selected when UV was computed
        };

        bool SaveLayers(const std::vector<LayerData>& layers, const std::string& path);
        std::vector<LayerData> LoadLayers(const std::string& path);
    };
}
```

- [ ] **Step 2: Update `SaveLayers` to write `face_set`**

In `src/Component/UVPatchStore.cpp`, replace the `arr.push_back` line:

```cpp
bool UVPatchStore::SaveLayers(const std::vector<LayerData>& layers, const std::string& path) {
    json j;
    json arr = json::array();
    for (auto& layer : layers) {
        json patch = json::array();
        for (auto& kv : layer.uvs)
            patch.push_back({{"vertex_idx", kv.first}, {"u", kv.second.x}, {"v", kv.second.y}});
        json faceArr = json::array();
        for (int fi : layer.faceSet)
            faceArr.push_back(fi);
        arr.push_back({
            {"texture_path", layer.texturePath},
            {"face_set", faceArr},
            {"patch", patch}
        });
    }
    j["layers"] = arr;
    std::ofstream f(path);
    if (!f) return false;
    f << j.dump(2);
    return true;
}
```

- [ ] **Step 3: Update `LoadLayers` to read `face_set`**

In `src/Component/UVPatchStore.cpp`, update the multi-layer branch:

```cpp
std::vector<UVPatchStore::LayerData> UVPatchStore::LoadLayers(const std::string& path) {
    std::vector<LayerData> result;
    std::ifstream f(path);
    if (!f) return result;
    json j;
    try { f >> j; } catch (...) { return result; }

    if (j.contains("layers")) {
        for (auto& layerJson : j["layers"]) {
            LayerData layer;
            layer.texturePath = layerJson.value("texture_path", "");
            if (layerJson.contains("face_set")) {
                for (auto& fi : layerJson["face_set"])
                    layer.faceSet.insert(fi.get<int>());
            }
            for (auto& elem : layerJson["patch"]) {
                int idx = elem["vertex_idx"].get<int>();
                layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
            }
            result.push_back(std::move(layer));
        }
    }
    else if (j.contains("patch")) {
        LayerData layer;
        layer.texturePath = j.value("texture_path", "");
        for (auto& elem : j["patch"]) {
            int idx = elem["vertex_idx"].get<int>();
            layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
        }
        result.push_back(std::move(layer));
    }
    return result;
}
```

- [ ] **Step 4: Update `ConfirmUV` to store `faceSet`**

In `src/Scene/MainScene.cpp`, replace `ConfirmUV`:

```cpp
void MainScene::ConfirmUV() {
    if (pendingUV.uvs.empty()) return;
    UVPatchStore::LayerData data;
    data.uvs         = pendingUV.uvs;
    data.texturePath = currentTexturePath;
    data.faceSet     = selector->GetSelectedFaces();
    frozenLayerInfos.push_back(data);
    mesh->AddFrozenLayer(pendingUV.uvs, mesh->GetTexID());
    mesh->BindTexture(0);
    mesh->UpdateUVBuffer({});
    mesh->SetUseTexture(false);
    pendingUV          = {};
    currentTexturePath = "";
    pendingSourceIndex = -1;   // always reset — guards DiscardPendingUV after confirm
    selector->ClearMultiSelect();
}
```

- [ ] **Step 5: Build and verify**

Build the project. No visual change expected yet — confirm it compiles without errors.

- [ ] **Step 6: Commit**

```bash
git add src/Component/UVPatchStore.h src/Component/UVPatchStore.cpp src/Scene/MainScene.cpp
git commit -m "feat: add faceSet to LayerData with JSON serialisation"
```

---

## Task 2: Selector::SetSelectedFaces

**Files:**
- Modify: `src/Component/Selector.h`
- Modify: `src/Component/Selector.cpp`

- [ ] **Step 1: Declare `SetSelectedFaces` in `Selector.h`**

Add after `ClearMultiSelect`:

```cpp
void ClearMultiSelect() { selectedFaces.clear(); RebuildHighlightBuffers(); }
void SetSelectedFaces(const std::unordered_set<int>& faces);
```

- [ ] **Step 2: Implement `SetSelectedFaces` in `Selector.cpp`**

Add before the closing `}` of the `CG` namespace:

```cpp
void Selector::SetSelectedFaces(const std::unordered_set<int>& faces) {
    selectedFaces = faces;
    RebuildHighlightBuffers();
}
```

- [ ] **Step 3: Build and verify**

Build. No visual change expected.

- [ ] **Step 4: Commit**

```bash
git add src/Component/Selector.h src/Component/Selector.cpp
git commit -m "feat: add Selector::SetSelectedFaces for re-edit restore"
```

---

## Task 3: TriMesh — Visibility, MoveFrozenLayer, UpdateFrozenLayer

**Files:**
- Modify: `src/Component/TriMesh.h`
- Modify: `src/Component/TriMesh.cpp`

- [ ] **Step 1: Add `visible` to `FrozenLayer` and declare new methods in `TriMesh.h`**

Replace the `FrozenLayer` struct and add method declarations:

```cpp
private:
    struct FrozenLayer {
        GLuint vao;
        GLuint uvVBO;
        GLuint texID;
        bool   visible = true;
    };
```

In the public section, add after `ClearFrozenLayers`:

```cpp
void SetFrozenLayerVisible(int index, bool visible);
void MoveFrozenLayer(int from, int to);
void UpdateFrozenLayer(int index,
                       const std::unordered_map<int, glm::vec2>& uvMap,
                       GLuint texID);
```

- [ ] **Step 2: Implement `SetFrozenLayerVisible` in `TriMesh.cpp`**

Add after `ClearFrozenLayers`:

```cpp
void TriMesh::SetFrozenLayerVisible(int index, bool visible) {
    if (index < 0 || index >= (int)frozenLayers.size()) return;
    frozenLayers[index].visible = visible;
}
```

- [ ] **Step 3: Implement `MoveFrozenLayer` in `TriMesh.cpp`**

```cpp
void TriMesh::MoveFrozenLayer(int from, int to) {
    if (from == to) return;
    if (from < 0 || from >= (int)frozenLayers.size()) return;
    if (to   < 0 || to   >= (int)frozenLayers.size()) return;
    FrozenLayer tmp = frozenLayers[from];
    frozenLayers.erase(frozenLayers.begin() + from);
    frozenLayers.insert(frozenLayers.begin() + to, tmp);
}
```

- [ ] **Step 4: Implement `UpdateFrozenLayer` in `TriMesh.cpp`**

The UV data layout is identical to `AddFrozenLayer` — re-upload to the existing VBO:

```cpp
void TriMesh::UpdateFrozenLayer(int index,
                                const std::unordered_map<int, glm::vec2>& uvMap,
                                GLuint texID)
{
    if (index < 0 || index >= (int)frozenLayers.size()) return;
    glm::vec2 fallback = { -1.0f, -1.0f };
    std::vector<glm::vec2> face_uvs;
    for (FaceHandle f : this->faces()) {
        TriMesh::ConstFaceVertexCCWIter it = this->cfv_ccwbegin(f);
        VertexHandle first = *it; ++it;
        uint face_triangles = this->valence(f) - 2;
        for (uint j = 0; j < face_triangles; ++j) {
            auto i0 = uvMap.find(first.idx());
            auto i1 = uvMap.find(it->idx());
            VertexHandle third = *(std::next(it));
            auto i2 = uvMap.find(third.idx());
            if (i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) {
                face_uvs.push_back(fallback);
                face_uvs.push_back(fallback);
                face_uvs.push_back(fallback);
            } else {
                face_uvs.push_back(i0->second);
                face_uvs.push_back(i1->second);
                face_uvs.push_back(i2->second);
            }
            ++it;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, frozenLayers[index].uvVBO);
    glBufferData(GL_ARRAY_BUFFER,
                 face_uvs.size() * sizeof(glm::vec2),
                 face_uvs.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    frozenLayers[index].texID   = texID;
    frozenLayers[index].visible = true;
}
```

- [ ] **Step 5: Update `Render()` to skip invisible layers**

In `TriMesh::Render()`, change the frozen layer loop from:

```cpp
for (auto& layer : frozenLayers) {
    glBindVertexArray(layer.vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, layer.texID);
    glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
}
```

to:

```cpp
for (auto& layer : frozenLayers) {
    if (!layer.visible) continue;
    glBindVertexArray(layer.vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, layer.texID);
    glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
}
```

- [ ] **Step 6: Build and verify**

Build. Run and add two frozen layers. They should render normally (no visual change yet).

- [ ] **Step 7: Commit**

```bash
git add src/Component/TriMesh.h src/Component/TriMesh.cpp
git commit -m "feat: add FrozenLayer visibility, MoveFrozenLayer, UpdateFrozenLayer"
```

---

## Task 4: RenderMode + Blend Shader

**Files:**
- Modify: `src/Component/TriMesh.h`
- Modify: `src/Component/TriMesh.cpp`
- Modify: `res/shaders/mesh_uv_frozen.fp`
- Modify: `src/Scene/MainScene.h`
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Add `RenderMode` enum and update `Render()` signature in `TriMesh.h`**

Add the enum before the class declaration:

```cpp
enum class RenderMode { Opaque, Blend };
```

Change `Render` declaration:

```cpp
void Render(const glm::mat4 proj, const glm::mat4 view, RenderMode mode);
```

Add `frozenBlendModeID` to private members (near the other frozen uniforms):

```cpp
GLuint frozenBlendModeID;
```

- [ ] **Step 2: Update `mesh_uv_frozen.fp` to support blend mode**

Replace the entire file:

```glsl
#version 430

uniform sampler2D texSampler;
uniform bool uBlendMode;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;

out vec4 vFragColor;

void main(void)
{
    if (fragTexCoord.x < 0.0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord);

    float diff = max(0.0, dot(normalize(vVaryingNormal), normalize(vVaryingLightDir)));
    vFragColor   = diff * texColor;
    vFragColor  += vec4(0.1, 0.1, 0.1, 0.0);
    if (!uBlendMode)
        vFragColor.a = 1.0;
}
```

If the build system does **not** auto-copy `res/shaders/` to the output directory, also manually copy to `build/Releasex64/res/shaders/mesh_uv_frozen.fp`.

- [ ] **Step 3: Query `frozenBlendModeID` in `CreateBuffers()`**

In `TriMesh::CreateBuffers()`, inside `#pragma region Frozen UV Shader`, after the existing uniform queries:

```cpp
frozenBlendModeID = glGetUniformLocation(programFrozen, "uBlendMode");
```

- [ ] **Step 4: Update `Render()` signature and blend logic in `TriMesh.cpp`**

Change the function signature:

```cpp
void TriMesh::Render(const glm::mat4 proj, const glm::mat4 view, RenderMode mode)
```

Replace the frozen layer rendering block (the `glUseProgram(programFrozen)` section):

```cpp
// Draw frozen layers
{
    bool blend = (mode == RenderMode::Blend);
    if (blend) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glUseProgram(programFrozen);
    glUniformMatrix4fv(frozenModelID, 1, GL_FALSE, &model[0][0]);
    glUniform1i(frozenBlendModeID, blend ? 1 : 0);
    for (auto& layer : frozenLayers) {
        if (!layer.visible) continue;
        glBindVertexArray(layer.vao);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, layer.texID);
        glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
    }
    if (blend) glDisable(GL_BLEND);
}
```

- [ ] **Step 5: Add `renderMode` to `MainScene.h`**

`RenderMode` is defined in `TriMesh.h` which `MainScene.h` already includes. Add the field to `MainScene`:

```cpp
RenderMode renderMode = RenderMode::Opaque;
```

- [ ] **Step 6: Update `MainScene::Render()` to pass `renderMode`**

Change the call from:

```cpp
mesh->Render(camera->GetProjectionMatrix(), camera->GetViewMatrix());
```

to:

```cpp
mesh->Render(camera->GetProjectionMatrix(), camera->GetViewMatrix(), renderMode);
```

Add a public accessor in `MainScene.h`:

```cpp
RenderMode GetRenderMode() const { return renderMode; }
void SetRenderMode(RenderMode m) { renderMode = m; }
```

- [ ] **Step 7: Build and verify**

Build and run. Frozen layers should look identical to before (Opaque is default). Confirm no compile errors.

- [ ] **Step 8: Commit**

```bash
git add src/Component/TriMesh.h src/Component/TriMesh.cpp \
        res/shaders/mesh_uv_frozen.fp \
        src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: add RenderMode (Opaque/Blend) with uBlendMode shader uniform"
```

---

## Task 5: MainScene Re-edit Methods

**Files:**
- Modify: `src/Scene/MainScene.h`
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Add `pendingSourceIndex` and new method declarations to `MainScene.h`**

In the private section, add:

```cpp
int pendingSourceIndex = -1;  // -1 = new layer, >= 0 = re-editing from layer i
```

In the public section, add:

```cpp
void ReEditLayer(int i);
void UpdateFrozenLayer(int i);
void MoveFrozenLayer(int from, int to);
void SetFrozenLayerVisible(int index, bool visible);
int  GetPendingSourceIndex() const { return pendingSourceIndex; }
```

- [ ] **Step 2: Implement `ReEditLayer` in `MainScene.cpp`**

Add after `LoadModel`:

```cpp
void MainScene::ReEditLayer(int i) {
    if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

    // Restore UV into pending state
    pendingUV.uvs   = frozenLayerInfos[i].uvs;
    pendingUV.valid = true;
    mesh->UpdateUVBuffer(pendingUV.uvs);

    // Reload texture from path
    GLuint prevID = mesh->GetTexID();
    if (prevID != 0) { glDeleteTextures(1, &prevID); mesh->BindTexture(0); }

    const std::string& texPath = frozenLayerInfos[i].texturePath;
    if (!texPath.empty()) {
        int w, h, ch;
        unsigned char* data = stbi_load(texPath.c_str(), &w, &h, &ch, 4);
        if (data) {
            GLuint texID;
            glGenTextures(1, &texID);
            glBindTexture(GL_TEXTURE_2D, texID);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            stbi_image_free(data);
            mesh->BindTexture(texID);
            mesh->SetUseTexture(true);
        }
    }
    currentTexturePath = texPath;

    // Restore multiselect (SetMode clears first, then SetSelectedFaces repopulates)
    selector->SetMode(Selector::Mode::MultiSelect);
    selector->SetSelectedFaces(frozenLayerInfos[i].faceSet);

    // Hide the original layer while editing
    mesh->SetFrozenLayerVisible(i, false);

    pendingSourceIndex = i;
}
```

- [ ] **Step 3: Implement `UpdateFrozenLayer` in `MainScene.cpp`**

```cpp
void MainScene::UpdateFrozenLayer(int i) {
    if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

    frozenLayerInfos[i].uvs         = pendingUV.uvs;
    frozenLayerInfos[i].texturePath = currentTexturePath;
    frozenLayerInfos[i].faceSet     = selector->GetSelectedFaces();

    GLuint texID = mesh->GetTexID();
    mesh->UpdateFrozenLayer(i, pendingUV.uvs, texID);   // sets visible=true internally

    // Clear pending state (texture ownership transferred to frozen layer)
    mesh->BindTexture(0);
    mesh->UpdateUVBuffer({});
    mesh->SetUseTexture(false);
    pendingUV          = {};
    currentTexturePath = "";
    pendingSourceIndex = -1;
    selector->ClearMultiSelect();
}
```

- [ ] **Step 4: Implement `MoveFrozenLayer` in `MainScene.cpp`**

```cpp
void MainScene::MoveFrozenLayer(int from, int to) {
    if (from == to) return;
    if (from < 0 || from >= (int)frozenLayerInfos.size()) return;
    if (to   < 0 || to   >= (int)frozenLayerInfos.size()) return;
    UVPatchStore::LayerData tmp = frozenLayerInfos[from];
    frozenLayerInfos.erase(frozenLayerInfos.begin() + from);
    frozenLayerInfos.insert(frozenLayerInfos.begin() + to, tmp);
    mesh->MoveFrozenLayer(from, to);
}
```

- [ ] **Step 5: Implement `SetFrozenLayerVisible` in `MainScene.cpp`**

```cpp
void MainScene::SetFrozenLayerVisible(int index, bool visible) {
    mesh->SetFrozenLayerVisible(index, visible);
}
```

- [ ] **Step 6: Update `DiscardPendingUV` to restore visibility**

Replace the existing `DiscardPendingUV`:

```cpp
void MainScene::DiscardPendingUV() {
    if (pendingSourceIndex >= 0) {
        mesh->SetFrozenLayerVisible(pendingSourceIndex, true);
        pendingSourceIndex = -1;
    }
    pendingUV = {};
    mesh->UpdateUVBuffer({});
    GLuint id = mesh->GetTexID();
    if (id != 0) {
        glDeleteTextures(1, &id);
        mesh->BindTexture(0);
    }
    mesh->SetUseTexture(false);
    currentTexturePath = "";
}
```

- [ ] **Step 7: Update `LoadModel` to reset re-edit state**

In `LoadModel`, after `pendingUV = {}`:

```cpp
if (pendingSourceIndex >= 0) {
    pendingSourceIndex = -1;  // mesh is being replaced, no layer to restore
}
```

- [ ] **Step 8: Build and verify**

Build. No visual change yet.

- [ ] **Step 9: Commit**

```bash
git add src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: add MainScene ReEditLayer, UpdateFrozenLayer, MoveFrozenLayer"
```

---

## Task 6: ControlWindow UI

**Files:**
- Modify: `src/Window/ControlWindow.h`
- Modify: `src/Window/ControlWindow.cpp`

- [ ] **Step 1: Add new members to `ControlWindow.h`**

Replace the existing private members block with:

```cpp
private:
    bool showDemoWindow;
    float faceColor[4] = { 1.0f, 0.6f, 0.0f, 1.0f };
    float vertColor[4] = { 0.2f, 1.0f, 0.8f, 1.0f };

    int         controlPage       = 0;
    bool        showWorkflow      = false;
    GLuint      pendingTexID      = 0;
    std::string pendingTexPath;
    int         pendingWeight     = -1;
    bool        showDiscardModal  = false;

    int         pendingSourceIndex  = -1;   // -1=new, >=0=re-editing from layer i
    int         reEditTargetIndex   = -1;   // re-edit queued behind discard modal
    bool        showConfirmEditModal = false;
```

- [ ] **Step 2: Add Render Mode toggle to Controls page (Page 0)**

In `ControlWindow::Display()`, after the `Clear All UVs` button and before the `+ New Texture` block:

```cpp
ImGui::Separator();
ImGui::Text("Render Mode");
{
    int rm = (int)targetScene->GetRenderMode();
    if (ImGui::RadioButton("Opaque", &rm, 0))
        targetScene->SetRenderMode(RenderMode::Opaque);
    ImGui::SameLine();
    if (ImGui::RadioButton("Blend",  &rm, 1))
        targetScene->SetRenderMode(RenderMode::Blend);
}
```

- [ ] **Step 3: Rewrite the Layers page (Page 1) with drag handles, pending row, and row-click re-edit**

Replace the entire `} else {` branch (Page 1) with:

```cpp
} else {
    ImGui::Text("Frozen Layers");
    ImGui::Separator();
    const auto& layers = targetScene->GetFrozenLayers();

    // Helper lambda — triggers re-edit immediately
    auto doReEdit = [&](int i) {
        pendingSourceIndex = i;
        targetScene->ReEditLayer(i);
        showWorkflow   = true;
        pendingTexID   = targetScene->GetMesh()->GetTexID();
        pendingTexPath = targetScene->GetCurrentTexturePath();
        pendingWeight  = -1;
    };

    int deleteIdx = -1;
    for (int i = 0; i < (int)layers.size(); i++) {
        std::string texName = "(no texture)";
        if (!layers[i].texturePath.empty()) {
            size_t pos = layers[i].texturePath.find_last_of("/\\");
            texName = (pos == std::string::npos)
                ? layers[i].texturePath
                : layers[i].texturePath.substr(pos + 1);
        }

        ImGui::PushID(i);

        // Drag handle
        ImGui::TextUnformatted("==");
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            ImGui::SetDragDropPayload("LAYER_DND", &i, sizeof(int));
            ImGui::Text("Layer %d", i);
            ImGui::EndDragDropSource();
        }
        ImGui::SameLine();

        // Clickable row text
        std::string rowLabel = "Layer " + std::to_string(i) + " - " + texName;
        if (ImGui::Selectable(rowLabel.c_str(), false,
                              ImGuiSelectableFlags_AllowOverlap)) {
            if (pendingTexID != 0 || showWorkflow) {
                reEditTargetIndex = i;
                showDiscardModal  = true;
            } else {
                doReEdit(i);
            }
        }

        // Drop target
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload =
                    ImGui::AcceptDragDropPayload("LAYER_DND")) {
                int from = *(const int*)payload->Data;
                if (from != i) {
                    // Keep pendingSourceIndex consistent
                    if      (pendingSourceIndex == from) pendingSourceIndex = i;
                    else if (from < i && pendingSourceIndex > from
                                     && pendingSourceIndex <= i) pendingSourceIndex--;
                    else if (from > i && pendingSourceIndex >= i
                                     && pendingSourceIndex <  from) pendingSourceIndex++;
                    targetScene->MoveFrozenLayer(from, i);
                }
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::SameLine();
        if (ImGui::Button(("Delete##" + std::to_string(i)).c_str()))
            deleteIdx = i;

        ImGui::PopID();
    }

    // Pending row (highlighted, no handle, no delete)
    if (pendingTexID != 0 || showWorkflow) {
        std::string pName = pendingTexPath.empty() ? "(no texture)" : [&]() {
            size_t pos = pendingTexPath.find_last_of("/\\");
            return pos == std::string::npos
                ? pendingTexPath
                : pendingTexPath.substr(pos + 1);
        }();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.2f, 1.0f));
        ImGui::Text("   [EDITING] %s", pName.c_str());
        ImGui::PopStyleColor();
    }

    if (deleteIdx >= 0) {
        // If deleting the source of the current re-edit, decouple
        if      (pendingSourceIndex == deleteIdx) pendingSourceIndex = -1;
        else if (pendingSourceIndex >  deleteIdx) pendingSourceIndex--;
        targetScene->RemoveFrozenLayer(deleteIdx);
    }
}
```

- [ ] **Step 4: Update the Confirm button to show the re-edit modal**

In the Texture Workflow window, replace the Confirm button block:

```cpp
if (pendingWeight < 0) ImGui::BeginDisabled();
if (ImGui::Button("Confirm")) {
    if (pendingSourceIndex >= 0) {
        showConfirmEditModal = true;
    } else {
        targetScene->ConfirmUV();
        pendingTexID   = 0;
        pendingTexPath = "";
        pendingWeight  = -1;
        showWorkflow   = false;
    }
}
if (pendingWeight < 0) ImGui::EndDisabled();
ImGui::SameLine();
if (ImGui::Button("Discard")) showDiscardModal = true;
```

- [ ] **Step 5: Add the ConfirmEdit modal after the Discard modal**

After the closing `}` of the existing Discard modal block, add:

```cpp
// ── Confirm Edit modal (re-edit only) ──────────────────────────────
if (showConfirmEditModal)
    ImGui::OpenPopup("ConfirmEdit?");

ImGui::SetNextWindowPos(ImVec2(1110, 700), ImGuiCond_Always);
if (ImGui::BeginPopupModal("ConfirmEdit?", nullptr,
                           ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::SetWindowFontScale(1.5f);
    ImGui::Text("Apply changes to Layer %d, or add as a new layer?",
                pendingSourceIndex);
    ImGui::Separator();

    if (ImGui::Button("Replace Layer")) {
        targetScene->UpdateFrozenLayer(pendingSourceIndex);
        pendingTexID          = 0;
        pendingTexPath        = "";
        pendingWeight         = -1;
        pendingSourceIndex    = -1;
        showWorkflow          = false;
        showConfirmEditModal  = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Add as New")) {
        targetScene->SetFrozenLayerVisible(pendingSourceIndex, true);
        pendingSourceIndex = -1;
        targetScene->ConfirmUV();
        pendingTexID         = 0;
        pendingTexPath       = "";
        pendingWeight        = -1;
        showWorkflow         = false;
        showConfirmEditModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        showConfirmEditModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
```

- [ ] **Step 6: Update the Discard modal to handle queued re-edit and re-edit cleanup**

Replace the `if (ImGui::Button("Discard"))` block inside the Discard modal:

```cpp
if (ImGui::Button("Discard")) {
    targetScene->DiscardPendingUV();   // restores visibility if re-edit
    pendingTexID         = 0;
    pendingTexPath       = "";
    pendingWeight        = -1;
    pendingSourceIndex   = -1;
    showWorkflow         = false;
    showDiscardModal     = false;
    ImGui::CloseCurrentPopup();

    // If a re-edit was queued, start it now
    if (reEditTargetIndex >= 0) {
        int target       = reEditTargetIndex;
        reEditTargetIndex = -1;
        pendingSourceIndex = target;
        targetScene->ReEditLayer(target);
        showWorkflow   = true;
        pendingTexID   = targetScene->GetMesh()->GetTexID();
        pendingTexPath = targetScene->GetCurrentTexturePath();
        pendingWeight  = -1;
    }
}
```

- [ ] **Step 7: Build and run — full smoke test**

Build and run. Verify:
1. **Layers page** shows `==` handles and clickable layer names.
2. **Drag** a layer handle to reorder — layers swap in the list and render in the new order.
3. **Click** a layer name → workflow window opens with that layer's texture and UV loaded; original layer disappears from the 3D view.
4. **Confirm → Replace Layer** → original position updated, layer reappears.
5. **Confirm → Add as New** → original layer reappears, new layer added at end.
6. **Discard** during re-edit → original layer reappears, workflow closes.
7. **Click** a layer while workflow is open → Discard modal appears; confirming discard then opens the clicked layer for edit.
8. **Render Mode** toggle (Controls page) → Blend mode uses texture alpha.
9. **Pending row** appears highlighted in Layers list while workflow is open.

- [ ] **Step 8: Commit**

```bash
git add src/Window/ControlWindow.h src/Window/ControlWindow.cpp
git commit -m "feat: frozen layer re-edit, drag reorder, blend mode UI"
```

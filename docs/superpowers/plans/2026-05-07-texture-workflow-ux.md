# Texture Workflow UX Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace scattered UV/texture buttons with a focused floating "Texture Workflow" window triggered by a `+ New Texture` button.

**Architecture:** All workflow state lives in `ControlWindow` (`showWorkflow`, `pendingTexID`, `pendingWeight`, `showDiscardModal`). `MainScene` gains `DiscardPendingUV()` and a `GLuint` return from `LoadTexture()`. The existing UV Preview window is removed; its canvas logic moves into the new workflow window.

**Tech Stack:** ImGui, OpenGL (GLEW), OpenMesh, C++17

---

## File Map

| File | Change |
|------|--------|
| `src/Scene/MainScene.h` | Change `LoadTexture()` return type → `GLuint`; add `DiscardPendingUV()`; add `GetCurrentTexturePath()` getter |
| `src/Scene/MainScene.cpp` | Implement the three above changes |
| `src/Window/ControlWindow.h` | Add 5 workflow state fields; add `#include <string>` |
| `src/Window/ControlWindow.cpp` | Remove old UV buttons + UV Preview window; add `+ New Texture` button; add Texture Workflow window; add Discard modal |

---

## Task 1 — Extend `MainScene` backend

**Files:**
- Modify: `src/Scene/MainScene.h`
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Update `MainScene.h`**

Replace:
```cpp
void LoadTexture();
```
With:
```cpp
GLuint LoadTexture();                               // returns 0 if cancelled/failed
void   DiscardPendingUV();                          // clears pending UV + deletes pending GL texture
const std::string& GetCurrentTexturePath() const { return currentTexturePath; }
```

- [ ] **Step 2: Update `LoadTexture()` in `MainScene.cpp`**

Replace the existing `void MainScene::LoadTexture()` body:
```cpp
GLuint MainScene::LoadTexture()
{
    const char* path = tinyfd_openFileDialog(
        "Select Texture", "", 0, nullptr, nullptr, 0);
    if (path == nullptr) return 0;

    int width, height, channels;
    unsigned char* data = stbi_load(path, &width, &height, &channels, 0);
    if (!data) return 0;

    GLuint texID;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);

    GLuint fmt = (channels == 4) ? GL_RGBA : GL_RGB;
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, width, height, 0, fmt, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    mesh->BindTexture(texID);
    mesh->SetUseTexture(true);
    currentTexturePath = path;
    stbi_image_free(data);
    return texID;
}
```

- [ ] **Step 3: Add `DiscardPendingUV()` to `MainScene.cpp`** (after `ConfirmUV`)

```cpp
void MainScene::DiscardPendingUV()
{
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

- [ ] **Step 4: Build and confirm it compiles**

Open the Visual Studio solution `cg-gui.sln` and build (Ctrl+Shift+B). Expected: 0 errors. The app should run identically to before — no visible behaviour change yet.

- [ ] **Step 5: Commit**

```
git add src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: LoadTexture returns GLuint, add DiscardPendingUV + GetCurrentTexturePath"
```

---

## Task 2 — Add workflow state to `ControlWindow`

**Files:**
- Modify: `src/Window/ControlWindow.h`

- [ ] **Step 1: Add `#include <string>` and state fields**

In `ControlWindow.h`, add `#include <string>` after the existing includes. Then add these five fields to the `private:` section (after `int uvWeight`):

```cpp
bool        showWorkflow     = false;
GLuint      pendingTexID     = 0;
std::string pendingTexPath;
int         pendingWeight    = -1;   // -1 = none selected
bool        showDiscardModal = false;
```

Also remove the existing `int uvWeight = 0;` field (it's no longer needed — weight state moves to `pendingWeight`).

- [ ] **Step 2: Build**

Build the solution. Expected: 0 errors.

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.h
git commit -m "feat: add texture workflow state fields to ControlWindow"
```

---

## Task 3 — Refactor Control Window: remove old UV UI, add `+ New Texture`

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

This task removes the UV Parameterization section (weight radios + Confirm UV + Load Texture) and the standalone UV Preview window, then adds the `+ New Texture` button.

- [ ] **Step 1: Replace the UV section in `ControlWindow::Display()`**

Find and remove this block (roughly lines 74–88):
```cpp
ImGui::Separator();
ImGui::Text("UV Parameterization");
int prevWeight = uvWeight;
ImGui::RadioButton("Uniform",   &uvWeight, 0); ImGui::SameLine();
ImGui::RadioButton("Cotangent", &uvWeight, 1); ImGui::SameLine();
ImGui::RadioButton("MeanValue", &uvWeight, 2);
if (uvWeight != prevWeight)
    targetScene->Parameterize((UVMapper::Weight)uvWeight);

ImGui::Separator();
ImGui::Text("UV Actions");
if (ImGui::Button("Confirm UV"))   targetScene->ConfirmUV();
if (ImGui::Button("Clear UVs"))    targetScene->ClearUVs();
if (ImGui::Button("Load Texture")) targetScene->LoadTexture();
if (ImGui::Button("Save Patch"))   targetScene->SaveUVPatch();
if (ImGui::Button("Load Patch"))   targetScene->LoadUVPatch();
```

Replace with:
```cpp
ImGui::Separator();
ImGui::Text("UV Patches");
if (ImGui::Button("Save Patch"))    targetScene->SaveUVPatch();
if (ImGui::Button("Load Patch"))    targetScene->LoadUVPatch();
if (ImGui::Button("Clear All UVs")) targetScene->ClearUVs();

ImGui::Separator();
{
    Selector* sel = targetScene->GetSelector();
    bool canStart = sel->GetMode() == Selector::Mode::MultiSelect
                 && !sel->GetSelectedFaces().empty();
    if (!canStart) ImGui::BeginDisabled();
    if (ImGui::Button("+ New Texture")) showWorkflow = true;
    if (!canStart) ImGui::EndDisabled();
}
```

- [ ] **Step 2: Remove the standalone UV Preview window**

Find and delete the entire block starting with `// UV Preview Window` and ending at the matching `ImGui::End();` (roughly lines 93–135):
```cpp
// UV Preview Window
ImGui::Begin("UV Preview");
{
    // ... entire UV Preview canvas block ...
}
ImGui::End();
```

- [ ] **Step 3: Build and run**

Build and launch. Verify:
- Control window shows "Save Patch", "Load Patch", "Clear All UVs", `+ New Texture`
- `+ New Texture` is greyed out unless MultiSelect mode is active with ≥1 face selected
- The UV Preview window no longer appears
- Clicking `+ New Texture` when enabled does nothing visible yet (just sets `showWorkflow = true` with no window rendering it)

- [ ] **Step 4: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "refactor: remove old UV buttons and UV Preview window, add + New Texture button"
```

---

## Task 4 — Add Texture Workflow window: canvas + Load Texture phase

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

Add the workflow window rendering after `ImGui::End()` (the Control window close) and before the Frozen Layers panel.

- [ ] **Step 1: Add the workflow window block**

Insert after `ImGui::End();` (Control window) and before `// Frozen Layers Panel`:

```cpp
// ── Texture Workflow Window ──────────────────────────────────────────
if (showWorkflow) {
    bool p_open = true;
    ImGui::SetNextWindowSize(ImVec2(360, 480), ImGuiCond_FirstUseEver);
    ImGui::Begin("Texture Workflow", &p_open, ImGuiWindowFlags_NoCollapse);

    // Canvas
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 avail     = ImGui::GetContentRegionAvail();
    float  size      = std::min(avail.x, avail.y - 110.0f);
    if (size < 100.0f) size = 200.0f;
    ImVec2 canvasEnd = ImVec2(canvasPos.x + size, canvasPos.y + size);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (pendingTexID != 0)
        dl->AddImage((ImTextureID)(intptr_t)pendingTexID, canvasPos, canvasEnd);
    else
        dl->AddRectFilled(canvasPos, canvasEnd, IM_COL32(40, 40, 40, 255));
    dl->AddRect(canvasPos, canvasEnd, IM_COL32(180, 180, 180, 255));

    if (pendingTexID != 0) {
        const auto& uvMap = targetScene->GetPendingUV().uvs;
        TriMesh* mesh = targetScene->GetMesh();
        for (auto fh : mesh->faces()) {
            TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(fh);
            VertexHandle vh0 = *it++, vh1 = *it++, vh2 = *it;
            auto i0 = uvMap.find(vh0.idx());
            auto i1 = uvMap.find(vh1.idx());
            auto i2 = uvMap.find(vh2.idx());
            if (i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) continue;
            if (i0->second.x < 0 || i1->second.x < 0 || i2->second.x < 0) continue;
            ImVec2 p0(canvasPos.x + i0->second.x * size, canvasPos.y + (1.0f - i0->second.y) * size);
            ImVec2 p1(canvasPos.x + i1->second.x * size, canvasPos.y + (1.0f - i1->second.y) * size);
            ImVec2 p2(canvasPos.x + i2->second.x * size, canvasPos.y + (1.0f - i2->second.y) * size);
            dl->AddTriangle(p0, p1, p2, IM_COL32(0, 230, 80, 200));
        }
    }

    ImGui::Dummy(ImVec2(size, size));

    // Load Texture button
    if (ImGui::Button("Load Texture")) {
        GLuint id = targetScene->LoadTexture();
        if (id != 0) {
            pendingTexID   = id;
            pendingTexPath = targetScene->GetCurrentTexturePath();
            pendingWeight  = -1;
        }
    }

    ImGui::End();
    if (!p_open) showDiscardModal = true;   // [X] intercepted below
}
```

- [ ] **Step 2: Build and run**

Launch the app. Select MultiSelect mode, click some faces, click `+ New Texture`. Verify:
- Workflow window opens with a dark grey canvas
- "Load Texture" button is visible
- Clicking "Load Texture" opens a file dialog; selecting an image displays the texture on the canvas
- [X] closes the window (Discard modal not yet implemented — `showDiscardModal` is set but nothing renders)

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: add Texture Workflow window with canvas and Load Texture button"
```

---

## Task 5 — Add weight buttons, Confirm, and Discard

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

After the "Load Texture" button inside the workflow window, add the weight + action row (only shown when texture is loaded).

- [ ] **Step 1: Add weight + action row**

Replace:
```cpp
    // Load Texture button
    if (ImGui::Button("Load Texture")) {
        GLuint id = targetScene->LoadTexture();
        if (id != 0) {
            pendingTexID   = id;
            pendingTexPath = targetScene->GetCurrentTexturePath();
            pendingWeight  = -1;
        }
    }
```
With:
```cpp
    // Load Texture button
    if (ImGui::Button("Load Texture")) {
        GLuint id = targetScene->LoadTexture();
        if (id != 0) {
            pendingTexID   = id;
            pendingTexPath = targetScene->GetCurrentTexturePath();
            pendingWeight  = -1;
        }
    }

    // Weight + Confirm/Discard (visible only after texture loaded)
    if (pendingTexID != 0) {
        ImGui::Separator();
        int prevWeight = pendingWeight;
        ImGui::RadioButton("Uniform",   &pendingWeight, 0); ImGui::SameLine();
        ImGui::RadioButton("Cotangent", &pendingWeight, 1); ImGui::SameLine();
        ImGui::RadioButton("MeanValue", &pendingWeight, 2);
        if (pendingWeight != prevWeight && pendingWeight >= 0)
            targetScene->Parameterize((UVMapper::Weight)pendingWeight);

        ImGui::Separator();
        if (pendingWeight < 0) ImGui::BeginDisabled();
        if (ImGui::Button("Confirm")) {
            targetScene->ConfirmUV();
            pendingTexID   = 0;
            pendingTexPath = "";
            pendingWeight  = -1;
            showWorkflow   = false;
        }
        if (pendingWeight < 0) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Discard")) showDiscardModal = true;
    }
```

- [ ] **Step 2: Build and run**

Launch the app. After loading a texture:
- Weight buttons appear (none selected initially)
- Clicking a weight triggers parameterization and updates the UV wireframe on the canvas
- "Confirm" is greyed out until a weight is selected
- Clicking "Confirm" closes the workflow window and commits the layer
- Clicking "Discard" sets `showDiscardModal = true` (modal not yet visible)

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: add weight selection, Confirm, and Discard button to workflow window"
```

---

## Task 6 — Add Discard confirmation modal and [X] close intercept

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

- [ ] **Step 1: Add the modal block**

After the `if (showWorkflow) { ... }` block (before the Frozen Layers panel), insert:

```cpp
// ── Discard confirmation modal ───────────────────────────────────────
if (showDiscardModal)
    ImGui::OpenPopup("DiscardWorkflow?");

if (ImGui::BeginPopupModal("DiscardWorkflow?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::Text("放棄這次設定？");
    ImGui::Text("已載入的 texture 和 UV 將被清除");
    ImGui::Separator();
    if (ImGui::Button("Cancel")) {
        showDiscardModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Discard")) {
        targetScene->DiscardPendingUV();
        pendingTexID     = 0;
        pendingTexPath   = "";
        pendingWeight    = -1;
        showWorkflow     = false;
        showDiscardModal = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
```

- [ ] **Step 2: Build and run — full flow test**

Verify all paths:

| Action | Expected result |
|--------|----------------|
| Click `+ New Texture` (faces selected) | Workflow window opens |
| Click `+ New Texture` (no faces / not MultiSelect) | Button is greyed, nothing happens |
| Load texture → select weight → Confirm | Layer added to Frozen Layers panel, workflow closes |
| Load texture → click Discard | Modal appears with "Cancel" and "Discard" |
| Modal → Cancel | Modal closes, workflow stays open |
| Modal → Discard | UV + texture cleared, workflow closes |
| Click [X] on workflow window | Same Discard modal appears |
| [X] → Discard | Same cleanup as above |

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: add Discard confirmation modal and [X] close intercept"
```

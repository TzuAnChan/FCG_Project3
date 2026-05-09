# UV Vertex Drag Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Allow the user to drag any UV vertex (boundary or interior) in the Texture Workflow canvas to manually adjust UV coordinates, with real-time 3D viewport update.

**Architecture:** `ControlWindow` holds drag state (`hoveredVertIdx`, `draggingVertIdx`) and handles mouse detection; on each drag event it calls `MainScene::MoveUVVertex(vertIdx, newUV)` which updates `pendingUV.uvs` and re-uploads the GPU VBO. All UV values are clamped to [0,1].

**Tech Stack:** C++17 · ImGui (DrawList + InvisibleButton) · OpenGL (via existing `UpdateUVBuffer`) · GLM

---

## Files

| File | Change |
|------|--------|
| `src/Scene/MainScene.h` | Declare `MoveUVVertex` |
| `src/Scene/MainScene.cpp` | Implement `MoveUVVertex` |
| `src/Window/ControlWindow.h` | Add `hoveredVertIdx`, `draggingVertIdx` fields |
| `src/Window/ControlWindow.cpp` | Replace `Dummy` → `InvisibleButton`, add interaction + visual feedback + state reset |

---

## Task 1: Add `MoveUVVertex` to MainScene

**Files:**
- Modify: `src/Scene/MainScene.h`
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Declare the method in MainScene.h**

In `src/Scene/MainScene.h`, add after `GetPendingSourceIndex()` declaration (line 75):

```cpp
void MoveUVVertex(int vertIdx, glm::vec2 newUV);
```

- [ ] **Step 2: Implement the method in MainScene.cpp**

Add at the end of `src/Scene/MainScene.cpp` (before the closing `}`):

```cpp
void MainScene::MoveUVVertex(int vertIdx, glm::vec2 newUV)
{
    pendingUV.uvs[vertIdx] = newUV;
    mesh->UpdateUVBuffer(pendingUV.uvs, selector->GetSelectedFaces());
}
```

- [ ] **Step 3: Build and verify it compiles**

Run the project build. Expected: no errors, no new warnings.

- [ ] **Step 4: Commit**

```
git add src/Scene/MainScene.h src/Scene/MainScene.cpp
git commit -m "feat: add MoveUVVertex to MainScene"
```

---

## Task 2: Add drag state fields to ControlWindow

**Files:**
- Modify: `src/Window/ControlWindow.h`

- [ ] **Step 1: Add fields to ControlWindow.h**

In `src/Window/ControlWindow.h`, add after `showConfirmEditModal` (line 31):

```cpp
int hoveredVertIdx  = -1;
int draggingVertIdx = -1;
```

- [ ] **Step 2: Build and verify it compiles**

Run the project build. Expected: no errors.

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.h
git commit -m "feat: add UV drag state fields to ControlWindow"
```

---

## Task 3: Add required includes to ControlWindow.cpp

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

The interaction logic uses `std::clamp` and `std::sqrt`, which require `<algorithm>` and `<cmath>`.

- [ ] **Step 1: Add includes**

In `src/Window/ControlWindow.cpp`, add after the existing includes (after line 9):

```cpp
#include <algorithm>
#include <cmath>
```

- [ ] **Step 2: Build and verify it compiles**

Run the project build. Expected: no errors.

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "chore: add algorithm and cmath includes to ControlWindow"
```

---

## Task 4: Replace Dummy with InvisibleButton and add interaction logic

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

The canvas section is inside `if (showWorkflow)`, around lines 256–287. The goal is to:
1. Draw hover/drag vertex circles after the wireframe triangles (still using `dl`)
2. Replace `ImGui::Dummy` with `ImGui::InvisibleButton`
3. Add interaction logic after the button

- [ ] **Step 1: Replace the canvas block**

Find this section (lines 268–287 inside `if (showWorkflow)`):

```cpp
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
```

Replace with:

```cpp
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

				// Visual feedback: hover (white outline) and drag (orange fill)
				auto drawVertCircle = [&](int idx, bool filled) {
					auto it = uvMap.find(idx);
					if (it == uvMap.end() || it->second.x < 0) return;
					float sx = canvasPos.x + it->second.x * size;
					float sy = canvasPos.y + (1.0f - it->second.y) * size;
					if (filled)
						dl->AddCircleFilled(ImVec2(sx, sy), 6.0f, IM_COL32(255, 140, 0, 255));
					else
						dl->AddCircle(ImVec2(sx, sy), 6.0f, IM_COL32(255, 255, 255, 220), 0, 1.5f);
				};
				if (hoveredVertIdx  != -1) drawVertCircle(hoveredVertIdx,  false);
				if (draggingVertIdx != -1) drawVertCircle(draggingVertIdx, true);
			}

			ImGui::InvisibleButton("uv_canvas", ImVec2(size, size));

			if (pendingTexID != 0) {
				ImVec2 mousePos = ImGui::GetMousePos();

				// Hover detection (only when not dragging)
				if (draggingVertIdx == -1) {
					if (ImGui::IsItemHovered()) {
						const auto& uvMap = targetScene->GetPendingUV().uvs;
						float bestDist = 8.0f;
						hoveredVertIdx = -1;
						for (const auto& [idx, uv] : uvMap) {
							if (uv.x < 0) continue;
							float sx = canvasPos.x + uv.x * size;
							float sy = canvasPos.y + (1.0f - uv.y) * size;
							float d = std::sqrt((mousePos.x - sx) * (mousePos.x - sx)
							                  + (mousePos.y - sy) * (mousePos.y - sy));
							if (d < bestDist) {
								bestDist = d;
								hoveredVertIdx = idx;
							}
						}
					} else {
						hoveredVertIdx = -1;
					}
				}

				// Start drag
				if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
				    && hoveredVertIdx != -1)
				{
					draggingVertIdx = hoveredVertIdx;
				}

				// Drag in progress
				if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1) {
					glm::vec2 newUV = {
						std::clamp((mousePos.x - canvasPos.x) / size, 0.0f, 1.0f),
						std::clamp(1.0f - (mousePos.y - canvasPos.y) / size, 0.0f, 1.0f)
					};
					targetScene->MoveUVVertex(draggingVertIdx, newUV);
					hoveredVertIdx = draggingVertIdx;
				}

				// End drag
				if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
					draggingVertIdx = -1;
				}
			}
```

- [ ] **Step 2: Build and verify it compiles**

Run the project build. Expected: no errors.

- [ ] **Step 3: Visual test — hover highlight**

1. Load a mesh, select some faces (MultiSelect), click `+ New Texture`
2. Load a texture, select a weight → UV wireframe appears on canvas
3. Move mouse over the canvas, hover near a UV vertex
4. Expected: white circle outline appears on the nearest vertex within 8px

- [ ] **Step 4: Visual test — drag updates 3D**

1. Continue from Step 3, click and drag a UV vertex
2. Expected: orange circle on the vertex, vertex moves with the mouse, texture mapping updates live in the 3D viewport

- [ ] **Step 5: Visual test — clamp at boundary**

1. Drag a vertex toward the canvas edge and continue past it
2. Expected: vertex stops at the canvas edge (UV stays at 0 or 1), does not go outside

- [ ] **Step 6: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: add UV vertex drag interaction to Texture Workflow canvas"
```

---

## Task 5: Reset drag state on workflow close and discard

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

Drag state must be cleared whenever the workflow closes, so stale indices don't persist.

- [ ] **Step 1: Reset on Discard button**

In the Discard modal's `"Discard"` button handler (around line 346), add after `showDiscardModal = false;`:

```cpp
					hoveredVertIdx  = -1;
					draggingVertIdx = -1;
```

- [ ] **Step 2: Reset on Confirm → new layer path**

In the `"Confirm"` button handler when `pendingSourceIndex < 0` (around line 315), add after `showWorkflow = false;`:

```cpp
						hoveredVertIdx  = -1;
						draggingVertIdx = -1;
```

- [ ] **Step 3: Reset on Confirm Edit → Replace Layer path**

In the `"Replace Layer"` button handler (around line 382), add after `showWorkflow = false;`:

```cpp
					hoveredVertIdx  = -1;
					draggingVertIdx = -1;
```

- [ ] **Step 4: Reset on Confirm Edit → Add as New path**

In the `"Add as New"` button handler (around line 392), add after `showWorkflow = false;`:

```cpp
					hoveredVertIdx  = -1;
					draggingVertIdx = -1;
```

- [ ] **Step 5: Build and verify it compiles**

Run the project build. Expected: no errors.

- [ ] **Step 6: Visual test — state clears on discard**

1. Start a workflow, drag a UV vertex
2. Click Discard → confirm
3. Open a new workflow with `+ New Texture`
4. Expected: no stale hover circle, hoveredVertIdx and draggingVertIdx are -1

- [ ] **Step 7: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "fix: reset UV drag state on workflow close and discard"
```

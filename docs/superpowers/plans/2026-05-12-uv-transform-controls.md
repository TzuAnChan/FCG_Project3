# UV Mesh Transform Controls Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add rotation, translation, scale, and horizontal/vertical flip controls to the Texture Workflow UV canvas, with transform state persisted in each FrozenLayer so re-editing a layer restores the previous transform.

**Architecture:** Pure C++ changes across four files. `UVPatchStore::LayerData` gains transform fields. `MainScene` API gets a `UVEditInfo` return struct and updated `ConfirmUV`/`UpdateFrozenLayer`/`ReEditLayer` signatures. `ControlWindow` adds transform state fields, two private helpers (`ApplyUVTransform`, `InverseTransformUV`), and a new UI section between the canvas and weight radio buttons.

**Tech Stack:** C++14 · ImGui (`DragFloat`, `Button`) · GLM (`glm::cos`, `glm::sin`, `glm::radians`, `glm::clamp`) · MSVC (no structured bindings — use `kv.first`/`kv.second`)

---

## Files

| File | Change |
|------|--------|
| `src/Component/UVPatchStore.h` | Add `baseUVs`, `uvRotationDeg`, `uvTranslation`, `uvScale`, `uvFlipH`, `uvFlipV` to `LayerData` |
| `src/Scene/MainScene.h` | Add `UVEditInfo` struct; update `ConfirmUV`, `UpdateFrozenLayer`, `ReEditLayer` signatures |
| `src/Scene/MainScene.cpp` | Implement updated `ConfirmUV`, `UpdateFrozenLayer`, `ReEditLayer` |
| `src/Window/ControlWindow.h` | Add transform state fields + declare private helpers |
| `src/Window/ControlWindow.cpp` | Implement helpers + Transform UI section + lifecycle wiring + custom drag update |

---

## Task 1: Extend UVPatchStore::LayerData and declare UVEditInfo

**Files:**
- Modify: `src/Component/UVPatchStore.h`
- Modify: `src/Scene/MainScene.h`

- [ ] **Step 1: Add transform fields to `LayerData`**

In `src/Component/UVPatchStore.h`, find:

```cpp
        struct LayerData {
            std::unordered_map<int, glm::vec2> uvs;
            std::string texturePath;
            std::unordered_set<int> faceSet;   // faces selected when UV was computed
        };
```

Replace with:

```cpp
        struct LayerData {
            std::unordered_map<int, glm::vec2> uvs;      // final (post-transform) UVs for rendering
            std::unordered_map<int, glm::vec2> baseUVs;  // pre-transform snapshot (empty = legacy layer)
            std::string texturePath;
            std::unordered_set<int> faceSet;
            float     uvRotationDeg = 0.0f;
            glm::vec2 uvTranslation = {0.0f, 0.0f};
            float     uvScale       = 1.0f;
            bool      uvFlipH       = false;
            bool      uvFlipV       = false;
        };
```

- [ ] **Step 2: Add `UVEditInfo` struct and update `MainScene.h` signatures**

In `src/Scene/MainScene.h`, find:

```cpp
namespace CG
{
	class MainScene
	{
```

Replace with:

```cpp
namespace CG
{
	struct UVEditInfo {
		std::unordered_map<int, glm::vec2> baseUVs;
		float     rotationDeg = 0.0f;
		glm::vec2 translation = {0.0f, 0.0f};
		float     scale       = 1.0f;
		bool      flipH       = false;
		bool      flipV       = false;
	};

	class MainScene
	{
```

Note: `UVEditInfo` needs `<unordered_map>` and `<glm/glm.hpp>` — both already included in `MainScene.h`.

- [ ] **Step 3: Update function signatures in `MainScene.h`**

Find:

```cpp
		void ConfirmUV();
```

Replace with:

```cpp
		void ConfirmUV(const UVEditInfo& info);
```

Find:

```cpp
		void ReEditLayer(int i);
		void UpdateFrozenLayer(int i);
```

Replace with:

```cpp
		UVEditInfo ReEditLayer(int i);
		void UpdateFrozenLayer(int i, const UVEditInfo& info);
```

- [ ] **Step 4: Build and verify**

Build the project in Visual Studio. Expected: compile errors in `MainScene.cpp` and `ControlWindow.cpp` where the old signatures are called — this is expected and will be fixed in Tasks 2 and 5.

- [ ] **Step 5: Commit**

```
git add src/Component/UVPatchStore.h src/Scene/MainScene.h
git commit -m "feat: add UVEditInfo struct and extend LayerData with transform fields"
```

---

## Task 2: Update MainScene.cpp — ConfirmUV, UpdateFrozenLayer, ReEditLayer

**Files:**
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Update `ReEditLayer`**

Find:

```cpp
	void MainScene::ReEditLayer(int i) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

		pendingUV.uvs   = frozenLayerInfos[i].uvs;
		pendingUV.valid = true;
		mesh->UpdateUVBuffer(pendingUV.uvs, frozenLayerInfos[i].faceSet);
```

Replace with:

```cpp
	UVEditInfo MainScene::ReEditLayer(int i) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return UVEditInfo{};

		const auto& layer = frozenLayerInfos[i];
		// Load pre-transform base UVs if available, otherwise fall back to final UVs (legacy layer)
		pendingUV.uvs   = layer.baseUVs.empty() ? layer.uvs : layer.baseUVs;
		pendingUV.valid = true;
		mesh->UpdateUVBuffer(pendingUV.uvs, layer.faceSet);
```

Find (still inside `ReEditLayer`, at the end):

```cpp
		mesh->SetFrozenLayerVisible(i, false);
		pendingSourceIndex = i;
	}
```

Replace with:

```cpp
		mesh->SetFrozenLayerVisible(i, false);
		pendingSourceIndex = i;

		UVEditInfo info;
		info.baseUVs      = pendingUV.uvs;  // same as what we loaded
		info.rotationDeg  = layer.uvRotationDeg;
		info.translation  = layer.uvTranslation;
		info.scale        = layer.uvScale;
		info.flipH        = layer.uvFlipH;
		info.flipV        = layer.uvFlipV;
		return info;
	}
```

- [ ] **Step 2: Update `UpdateFrozenLayer`**

Find:

```cpp
	void MainScene::UpdateFrozenLayer(int i) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

		frozenLayerInfos[i].uvs         = pendingUV.uvs;
		frozenLayerInfos[i].texturePath = currentTexturePath;
		frozenLayerInfos[i].faceSet     = selector->GetSelectedFaces();
```

Replace with:

```cpp
	void MainScene::UpdateFrozenLayer(int i, const UVEditInfo& info) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

		frozenLayerInfos[i].uvs            = pendingUV.uvs;
		frozenLayerInfos[i].baseUVs        = info.baseUVs;
		frozenLayerInfos[i].uvRotationDeg  = info.rotationDeg;
		frozenLayerInfos[i].uvTranslation  = info.translation;
		frozenLayerInfos[i].uvScale        = info.scale;
		frozenLayerInfos[i].uvFlipH        = info.flipH;
		frozenLayerInfos[i].uvFlipV        = info.flipV;
		frozenLayerInfos[i].texturePath    = currentTexturePath;
		frozenLayerInfos[i].faceSet        = selector->GetSelectedFaces();
```

- [ ] **Step 3: Update `ConfirmUV`**

Find:

```cpp
	void MainScene::ConfirmUV() {
		if (pendingUV.uvs.empty()) return;
		UVPatchStore::LayerData data;
		data.uvs         = pendingUV.uvs;
		data.texturePath = currentTexturePath;
		data.faceSet     = selector->GetSelectedFaces();
```

Replace with:

```cpp
	void MainScene::ConfirmUV(const UVEditInfo& info) {
		if (pendingUV.uvs.empty()) return;
		UVPatchStore::LayerData data;
		data.uvs            = pendingUV.uvs;
		data.baseUVs        = info.baseUVs;
		data.uvRotationDeg  = info.rotationDeg;
		data.uvTranslation  = info.translation;
		data.uvScale        = info.scale;
		data.uvFlipH        = info.flipH;
		data.uvFlipV        = info.flipV;
		data.texturePath    = currentTexturePath;
		data.faceSet        = selector->GetSelectedFaces();
```

- [ ] **Step 4: Build and verify**

Build the project. Expected: compile errors in `ControlWindow.cpp` only (still calling old signatures). `MainScene.cpp` itself should compile clean.

- [ ] **Step 5: Commit**

```
git add src/Scene/MainScene.cpp
git commit -m "feat: update ConfirmUV, UpdateFrozenLayer, ReEditLayer to persist transform state"
```

---

## Task 3: Add transform state and helpers to ControlWindow

**Files:**
- Modify: `src/Window/ControlWindow.h`
- Modify: `src/Window/ControlWindow.cpp`

- [ ] **Step 1: Add transform fields to `ControlWindow.h`**

In `src/Window/ControlWindow.h`, find:

```cpp
		int hoveredVertIdx  = -1;
		int draggingVertIdx = -1;
		float     zoomScale = 1.0f;          // 1.0 = fit-to-canvas (minimum), max 10.0
		glm::vec2 panOffset = {0.0f, 0.0f};  // UV coordinate at canvas top-left
```

Replace with:

```cpp
		int hoveredVertIdx  = -1;
		int draggingVertIdx = -1;
		float     zoomScale = 1.0f;          // 1.0 = fit-to-canvas (minimum), max 10.0
		glm::vec2 panOffset = {0.0f, 0.0f};  // UV coordinate at canvas top-left

		// UV transform state
		std::unordered_map<int, glm::vec2> uvBaseUVs;
		float     uvRotationDeg = 0.0f;
		glm::vec2 uvTranslation = {0.0f, 0.0f};
		float     uvScale       = 1.0f;
		bool      uvFlipH       = false;
		bool      uvFlipV       = false;
```

- [ ] **Step 2: Declare private helpers in `ControlWindow.h`**

In `src/Window/ControlWindow.h`, find:

```cpp
	private:
		MainScene* targetScene;
```

Replace with:

```cpp
	private:
		void ApplyUVTransform();
		glm::vec2 InverseTransformUV(glm::vec2 finalUV) const;

	private:
		MainScene* targetScene;
```

- [ ] **Step 3: Add `#include <unordered_map>` to `ControlWindow.h`**

In `src/Window/ControlWindow.h`, find:

```cpp
#include <Scene/MainScene.h>
#include <glm/glm.hpp>
#include <string>
```

Replace with:

```cpp
#include <Scene/MainScene.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
```

- [ ] **Step 4: Implement `ApplyUVTransform()` in `ControlWindow.cpp`**

At the bottom of `ControlWindow.cpp`, before the closing `}` of `namespace CG`, add:

```cpp
	void ControlWindow::ApplyUVTransform()
	{
		if (uvBaseUVs.empty()) return;

		// Compute centroid from valid base UV vertices
		glm::vec2 centroid = {0.0f, 0.0f};
		int count = 0;
		for (const auto& kv : uvBaseUVs) {
			if (kv.second.x < 0) continue;
			centroid.x += kv.second.x;
			centroid.y += kv.second.y;
			count++;
		}
		if (count == 0) return;
		centroid.x /= (float)count;
		centroid.y /= (float)count;

		float rad  = glm::radians(uvRotationDeg);
		float cosA = glm::cos(rad);
		float sinA = glm::sin(rad);

		for (const auto& kv : uvBaseUVs) {
			if (kv.second.x < 0) continue;
			glm::vec2 p = kv.second - centroid;
			if (uvFlipH) p.x = -p.x;
			if (uvFlipV) p.y = -p.y;
			glm::vec2 rotated = {p.x * cosA - p.y * sinA,
			                     p.x * sinA + p.y * cosA};
			rotated *= uvScale;
			rotated += centroid;
			rotated += uvTranslation;
			targetScene->MoveUVVertex(kv.first, rotated);
		}
	}
```

- [ ] **Step 5: Implement `InverseTransformUV()` in `ControlWindow.cpp`**

Immediately after `ApplyUVTransform()`, add:

```cpp
	glm::vec2 ControlWindow::InverseTransformUV(glm::vec2 finalUV) const
	{
		if (uvBaseUVs.empty()) return finalUV;

		// Recompute centroid (same as ApplyUVTransform)
		glm::vec2 centroid = {0.0f, 0.0f};
		int count = 0;
		for (const auto& kv : uvBaseUVs) {
			if (kv.second.x < 0) continue;
			centroid.x += kv.second.x;
			centroid.y += kv.second.y;
			count++;
		}
		if (count == 0) return finalUV;
		centroid.x /= (float)count;
		centroid.y /= (float)count;

		float rad  = glm::radians(-uvRotationDeg);  // inverse rotation
		float cosA = glm::cos(rad);
		float sinA = glm::sin(rad);

		glm::vec2 p = finalUV - uvTranslation;
		p -= centroid;
		if (uvScale != 0.0f) p /= uvScale;
		glm::vec2 unrotated = {p.x * cosA - p.y * sinA,
		                       p.x * sinA + p.y * cosA};
		if (uvFlipH) unrotated.x = -unrotated.x;
		if (uvFlipV) unrotated.y = -unrotated.y;
		unrotated += centroid;
		return unrotated;
	}
```

- [ ] **Step 6: Build and verify**

Build the project. Expected: compile errors from ControlWindow.cpp still calling old `ConfirmUV()` / `UpdateFrozenLayer(i)` — to be fixed in Task 5. The two new methods themselves should compile clean.

- [ ] **Step 7: Commit**

```
git add src/Window/ControlWindow.h src/Window/ControlWindow.cpp
git commit -m "feat: add UV transform state fields and ApplyUVTransform/InverseTransformUV helpers"
```

---

## Task 4: Add Transform UI section

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

The Transform section goes between the canvas area and the weight radio buttons. It is wrapped inside `if (pendingTexID != 0)`.

- [ ] **Step 1: Insert Transform UI section**

In `src/Window/ControlWindow.cpp`, find:

```cpp
			// Weight + Confirm/Discard (visible only after texture loaded)
			if (pendingTexID != 0) {
				ImGui::Separator();
				int prevWeight = pendingWeight;
```

Replace with:

```cpp
			// Weight + Confirm/Discard (visible only after texture loaded)
			if (pendingTexID != 0) {
				ImGui::Separator();
				ImGui::Text("Transform");

				bool transformChanged = false;
				if (ImGui::DragFloat("Rotation (deg)", &uvRotationDeg, 0.5f))
					transformChanged = true;

				float transArr[2] = {uvTranslation.x, uvTranslation.y};
				if (ImGui::DragFloat2("Translation", transArr, 0.001f)) {
					uvTranslation.x = transArr[0];
					uvTranslation.y = transArr[1];
					transformChanged = true;
				}
				if (ImGui::DragFloat("Scale", &uvScale, 0.01f, 0.01f, 10.0f))
					transformChanged = true;

				if (transformChanged)
					ApplyUVTransform();

				if (ImGui::Button("Flip H")) { uvFlipH = !uvFlipH; ApplyUVTransform(); }
				ImGui::SameLine();
				if (ImGui::Button("Flip V")) { uvFlipV = !uvFlipV; ApplyUVTransform(); }
				ImGui::SameLine();
				if (ImGui::Button("Reset Transform")) {
					uvRotationDeg = 0.0f;
					uvTranslation = {0.0f, 0.0f};
					uvScale       = 1.0f;
					uvFlipH       = false;
					uvFlipV       = false;
					ApplyUVTransform();
				}

				ImGui::Separator();
				int prevWeight = pendingWeight;
```

- [ ] **Step 2: Build and verify**

Build the project. Expected: no new compile errors. The UI section appears in the workflow window. (Transform calls will be no-ops until lifecycle is wired in Task 5.)

- [ ] **Step 3: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: add Transform UI section (rotation, translation, scale, flip, reset)"
```

---

## Task 5: Wire lifecycle events in ControlWindow.cpp

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

This task fixes all remaining compile errors and wires every lifecycle event.

- [ ] **Step 1: + New Texture — snapshot after parameterize, reset transform**

Find:

```cpp
					if (ImGui::Button("+ New Texture")) {
						showWorkflow = true;
						pendingWeight = 0;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						targetScene->Parameterize(UVMapper::Weight::MeanValue);
					}
```

Replace with:

```cpp
					if (ImGui::Button("+ New Texture")) {
						showWorkflow = true;
						pendingWeight = 0;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						targetScene->Parameterize(UVMapper::Weight::MeanValue);
						uvBaseUVs     = targetScene->GetPendingUV().uvs;
						uvRotationDeg = 0.0f;
						uvTranslation = {0.0f, 0.0f};
						uvScale       = 1.0f;
						uvFlipH       = false;
						uvFlipV       = false;
					}
```

- [ ] **Step 2: doReEdit — restore saved transform from layer**

Find:

```cpp
				auto doReEdit = [&](int i) {
					pendingSourceIndex = i;
					targetScene->ReEditLayer(i);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;  // Custom: preserve existing vertex layout
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
				};
```

Replace with:

```cpp
				auto doReEdit = [&](int i) {
					pendingSourceIndex = i;
					UVEditInfo info    = targetScene->ReEditLayer(i);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;  // Custom: preserve existing vertex layout
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = info.baseUVs;
					uvRotationDeg = info.rotationDeg;
					uvTranslation = info.translation;
					uvScale       = info.scale;
					uvFlipH       = info.flipH;
					uvFlipV       = info.flipV;
					ApplyUVTransform();
				};
```

- [ ] **Step 3: Load Texture — snapshot, reset transform**

Find:

```cpp
			if (ImGui::Button("Load Texture")) {
				GLuint id = targetScene->LoadTexture();
				if (id != 0) {
					pendingTexID   = id;
					pendingTexPath = targetScene->GetCurrentTexturePath();
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
				}
			}
```

Replace with:

```cpp
			if (ImGui::Button("Load Texture")) {
				GLuint id = targetScene->LoadTexture();
				if (id != 0) {
					pendingTexID   = id;
					pendingTexPath = targetScene->GetCurrentTexturePath();
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = targetScene->GetPendingUV().uvs;
					uvRotationDeg = 0.0f;
					uvTranslation = {0.0f, 0.0f};
					uvScale       = 1.0f;
					uvFlipH       = false;
					uvFlipV       = false;
				}
			}
```

- [ ] **Step 4: Weight change — re-snapshot, preserve transform params, re-apply**

Find:

```cpp
				if (pendingWeight != prevWeight) {
					if (pendingWeight != 3)
						targetScene->Parameterize((UVMapper::Weight)pendingWeight);
					// Switching to Custom: no recompute, positions unchanged
				}
```

Replace with:

```cpp
				if (pendingWeight != prevWeight) {
					if (pendingWeight != 3) {
						targetScene->Parameterize((UVMapper::Weight)pendingWeight);
						// Re-snapshot from new parameterization, keep current transform params
						uvBaseUVs = targetScene->GetPendingUV().uvs;
						ApplyUVTransform();
					}
					// Switching to Custom: no recompute, positions unchanged
				}
```

- [ ] **Step 5: Confirm (new layer path) — save transform, then clear**

Find:

```cpp
					} else {
						targetScene->ConfirmUV();
						pendingTexID   = 0;
						pendingTexPath = "";
						pendingWeight  = 0;
						hoveredVertIdx  = -1;
						draggingVertIdx = -1;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						showWorkflow   = false;
					}
```

Replace with:

```cpp
					} else {
						UVEditInfo info;
						info.baseUVs     = uvBaseUVs;
						info.rotationDeg = uvRotationDeg;
						info.translation = uvTranslation;
						info.scale       = uvScale;
						info.flipH       = uvFlipH;
						info.flipV       = uvFlipV;
						targetScene->ConfirmUV(info);
						pendingTexID   = 0;
						pendingTexPath = "";
						pendingWeight  = 0;
						hoveredVertIdx  = -1;
						draggingVertIdx = -1;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						uvBaseUVs.clear();
						uvRotationDeg = 0.0f;
						uvTranslation = {0.0f, 0.0f};
						uvScale       = 1.0f;
						uvFlipH       = false;
						uvFlipV       = false;
						showWorkflow   = false;
					}
```

- [ ] **Step 6: Discard button handler — clear transform (no save)**

Find:

```cpp
				if (ImGui::Button("Discard")) {
					targetScene->DiscardPendingUV();
					pendingTexID         = 0;
					pendingTexPath       = "";
					pendingWeight        = 0;
					pendingSourceIndex   = -1;
					showWorkflow         = false;
					showDiscardModal     = false;
					hoveredVertIdx  = -1;
					draggingVertIdx = -1;
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					ImGui::CloseCurrentPopup();
```

Replace with:

```cpp
				if (ImGui::Button("Discard")) {
					targetScene->DiscardPendingUV();
					pendingTexID         = 0;
					pendingTexPath       = "";
					pendingWeight        = 0;
					pendingSourceIndex   = -1;
					showWorkflow         = false;
					showDiscardModal     = false;
					hoveredVertIdx  = -1;
					draggingVertIdx = -1;
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs.clear();
					uvRotationDeg = 0.0f;
					uvTranslation = {0.0f, 0.0f};
					uvScale       = 1.0f;
					uvFlipH       = false;
					uvFlipV       = false;
					ImGui::CloseCurrentPopup();
```

- [ ] **Step 7: Discard → re-edit path — restore from layer**

Find (inside `if (reEditTargetIndex >= 0)` block after the Discard button):

```cpp
				if (reEditTargetIndex >= 0) {
					int target        = reEditTargetIndex;
					reEditTargetIndex = -1;
					pendingSourceIndex = target;
					targetScene->ReEditLayer(target);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
				}
```

Replace with:

```cpp
				if (reEditTargetIndex >= 0) {
					int target        = reEditTargetIndex;
					reEditTargetIndex = -1;
					pendingSourceIndex = target;
					UVEditInfo info    = targetScene->ReEditLayer(target);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = info.baseUVs;
					uvRotationDeg = info.rotationDeg;
					uvTranslation = info.translation;
					uvScale       = info.scale;
					uvFlipH       = info.flipH;
					uvFlipV       = info.flipV;
					ApplyUVTransform();
				}
```

- [ ] **Step 8: Replace Layer — save transform, then clear**

Find:

```cpp
			if (ImGui::Button("Replace Layer")) {
				targetScene->UpdateFrozenLayer(pendingSourceIndex);
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				pendingSourceIndex   = -1;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				ImGui::CloseCurrentPopup();
			}
```

Replace with:

```cpp
			if (ImGui::Button("Replace Layer")) {
				UVEditInfo info;
				info.baseUVs     = uvBaseUVs;
				info.rotationDeg = uvRotationDeg;
				info.translation = uvTranslation;
				info.scale       = uvScale;
				info.flipH       = uvFlipH;
				info.flipV       = uvFlipV;
				targetScene->UpdateFrozenLayer(pendingSourceIndex, info);
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				pendingSourceIndex   = -1;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				uvBaseUVs.clear();
				uvRotationDeg = 0.0f;
				uvTranslation = {0.0f, 0.0f};
				uvScale       = 1.0f;
				uvFlipH       = false;
				uvFlipV       = false;
				ImGui::CloseCurrentPopup();
			}
```

- [ ] **Step 9: Add as New — save transform, then clear**

Find:

```cpp
			if (ImGui::Button("Add as New")) {
				targetScene->SetFrozenLayerVisible(pendingSourceIndex, true);
				pendingSourceIndex = -1;
				targetScene->ConfirmUV();
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				ImGui::CloseCurrentPopup();
			}
```

Replace with:

```cpp
			if (ImGui::Button("Add as New")) {
				targetScene->SetFrozenLayerVisible(pendingSourceIndex, true);
				pendingSourceIndex = -1;
				UVEditInfo info;
				info.baseUVs     = uvBaseUVs;
				info.rotationDeg = uvRotationDeg;
				info.translation = uvTranslation;
				info.scale       = uvScale;
				info.flipH       = uvFlipH;
				info.flipV       = uvFlipV;
				targetScene->ConfirmUV(info);
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				uvBaseUVs.clear();
				uvRotationDeg = 0.0f;
				uvTranslation = {0.0f, 0.0f};
				uvScale       = 1.0f;
				uvFlipH       = false;
				uvFlipV       = false;
				ImGui::CloseCurrentPopup();
			}
```

- [ ] **Step 10: Build and verify**

Build the project. Expected: **no compile errors**. All old signature calls are now updated.

- [ ] **Step 11: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: wire UV transform lifecycle — snapshot, restore, save on all workflow paths"
```

---

## Task 6: Update Custom mode vertex drag to use inverse transform

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

When a vertex is dragged in any mode, the mouse position gives a "final UV" position (in transformed space). We need to inverse-transform this to update `uvBaseUVs`, then re-apply all transforms. After non-Custom interior re-solve, we must also update `uvBaseUVs` for interior vertices.

- [ ] **Step 1: Update the drag-in-progress block**

Find:

```cpp
				// Drag in progress
				if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1) {
					glm::vec2 newUV = {
						glm::clamp(panOffset.x + (mousePos.x - canvasPos.x) / (size * zoomScale), 0.0f, 1.0f),
						glm::clamp(panOffset.y + (mousePos.y - canvasPos.y) / (size * zoomScale), 0.0f, 1.0f)
					};
					targetScene->MoveUVVertex(draggingVertIdx, newUV);
					hoveredVertIdx = draggingVertIdx;
					if (pendingWeight != 3) {
						// Non-Custom: re-solve interior each frame while dragging boundary
						targetScene->ResolveInteriorWithCurrentBoundary(
							(UVMapper::Weight)pendingWeight);
					}
				}
```

Replace with:

```cpp
				// Drag in progress
				if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1) {
					glm::vec2 finalUV = {
						glm::clamp(panOffset.x + (mousePos.x - canvasPos.x) / (size * zoomScale), 0.0f, 1.0f),
						glm::clamp(panOffset.y + (mousePos.y - canvasPos.y) / (size * zoomScale), 0.0f, 1.0f)
					};
					// Update base UV via inverse transform, then re-apply all transforms
					uvBaseUVs[draggingVertIdx] = InverseTransformUV(finalUV);
					ApplyUVTransform();
					hoveredVertIdx = draggingVertIdx;
					if (pendingWeight != 3) {
						// Non-Custom: re-solve interior each frame while dragging boundary
						targetScene->ResolveInteriorWithCurrentBoundary(
							(UVMapper::Weight)pendingWeight);
						// Sync baseUVs for all vertices after interior re-solve
						const auto& uvMap = targetScene->GetPendingUV().uvs;
						for (const auto& kv : uvMap) {
							if (kv.second.x < 0) continue;
							uvBaseUVs[kv.first] = InverseTransformUV(kv.second);
						}
					}
				}
```

- [ ] **Step 2: Build and verify**

Build the project. Expected: no compile errors.

- [ ] **Step 3: Manual smoke tests**

1. Load mesh → MultiSelect faces → `+ New Texture` → load texture
2. Drag `Rotation` slider → UV mesh rotates around its centroid; texture and wireframe rotate together
3. Set rotation to 90° → mesh rotates 90°; change to 45° → mesh is at 45° (absolute, not additive)
4. Drag `Translation` → UV mesh shifts in UV space
5. Drag `Scale` → UV mesh scales around centroid
6. Click `Flip H` → UV mesh mirrors horizontally; click again → mirrors back
7. Click `Flip V` → UV mesh mirrors vertically
8. Click `Reset Transform` → all params reset to 0/0/1/false, UV returns to parameterized position
9. Set rotation 45°, scale 1.5 → drag a boundary vertex → vertex follows mouse correctly
10. Switch weight from MeanValue to Uniform → base UVs update, rotation 45° is preserved and re-applied
11. Confirm layer → open `doReEdit` on that layer → rotation 45° / scale 1.5 are restored
12. Discard → re-open `+ New Texture` → transform fields reset to neutral

- [ ] **Step 4: Commit**

```
git add src/Window/ControlWindow.cpp
git commit -m "feat: update vertex drag to use inverse transform and sync baseUVs after interior re-solve"
```

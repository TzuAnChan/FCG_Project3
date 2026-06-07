# Model Wireframe Toggle Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a Controls-panel checkbox that shows/hides the full-model wireframe edge overlay (default ON), as a runtime view setting (not persisted).

**Architecture:** A `bool showWireframe` flag on `TriMesh` gates the existing wireframe draw block; `MainScene` exposes inline passthrough accessors (mirroring `GetRenderMode`/`SetRenderMode`); `ControlWindow` adds an ImGui checkbox after the Render Mode block.

**Tech Stack:** C++17, OpenGL 4.3, Dear ImGui. Built with Visual Studio 2022 (MSBuild).

---

## Testing Note (read first)

This codebase has **no automated test framework**. Verification is **build success + manual visual check** (do NOT add a test harness — YAGNI).

### Build command (used in every task)

Run from `D:\CG_res\CG_P3\FCG_Project3`:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" cg-gui.sln /p:Configuration=Release /p:Platform=x64 -v:minimal
```

Expected on success: `Build succeeded.` with `0 Error(s)`.

**Indentation:** all files in `src/` use **tabs**. Match the surrounding indentation when inserting code.

---

## File Structure

| File | Responsibility | Change |
|------|----------------|--------|
| `src/Component/TriMesh.h` | Mesh GPU state + interface | `showWireframe` member + inline get/set accessors |
| `src/Component/TriMesh.cpp` | Rendering | Guard the wireframe draw block with `if (showWireframe)` |
| `src/Scene/MainScene.h` | Scene API | Inline passthrough `GetShowWireframe`/`SetShowWireframe` |
| `src/Window/ControlWindow.cpp` | Controls panel UI | "Wireframe" checkbox after Render Mode |

---

## Task 1: Flag, accessors, and render guard (TriMesh + MainScene)

**Files:**
- Modify: `src/Component/TriMesh.h` (accessors ~line 53, private member ~line 172)
- Modify: `src/Component/TriMesh.cpp` (wireframe block, lines 203-219)
- Modify: `src/Scene/MainScene.h` (accessors ~line 63)

- [ ] **Step 1: Add inline accessors to TriMesh.h**

Find:
```cpp
		void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);
```
Add after it:
```cpp
		void SetShowWireframe(bool b) { showWireframe = b; }
		bool GetShowWireframe() const { return showWireframe; }
```

- [ ] **Step 2: Add the private member to TriMesh.h**

Find:
```cpp
		glm::vec3 colorLine;
```
Add after it:
```cpp
		bool showWireframe = true;
```

- [ ] **Step 3: Guard the wireframe draw block in TriMesh.cpp**

Find exactly this block:
```cpp
#pragma region Wireframe Rendering
		glUseProgram(programLine);
		glBindVertexArray(wVAO);

		glUniformMatrix4fv(lModelID, 1, GL_FALSE, &model[0][0]);
		glUniform3fv(lMatKdID, 1, &colorLine[0]);

		// update data to UBO for MVP
		glBindBuffer(GL_UNIFORM_BUFFER, wUBO);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
		glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
		glBindBuffer(GL_UNIFORM_BUFFER, 0);

		glLineWidth(1.5f);
		// Draw wireframe mesh
		glDrawArrays(GL_LINES, 0, this->n_edges() * 2);
#pragma endregion
```
Replace with (wrap the body in `if (showWireframe) { ... }`, adding one tab of indent to the wrapped lines):
```cpp
#pragma region Wireframe Rendering
		if (showWireframe) {
			glUseProgram(programLine);
			glBindVertexArray(wVAO);

			glUniformMatrix4fv(lModelID, 1, GL_FALSE, &model[0][0]);
			glUniform3fv(lMatKdID, 1, &colorLine[0]);

			// update data to UBO for MVP
			glBindBuffer(GL_UNIFORM_BUFFER, wUBO);
			glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
			glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
			glBindBuffer(GL_UNIFORM_BUFFER, 0);

			glLineWidth(1.5f);
			// Draw wireframe mesh
			glDrawArrays(GL_LINES, 0, this->n_edges() * 2);
		}
#pragma endregion
```

- [ ] **Step 4: Add passthrough accessors to MainScene.h**

Find:
```cpp
		RenderMode GetRenderMode() const { return renderMode; }
		void SetRenderMode(RenderMode m) { renderMode = m; }
```
Add after it:
```cpp
		bool GetShowWireframe() const { return mesh->GetShowWireframe(); }
		void SetShowWireframe(bool b) { mesh->SetShowWireframe(b); }
```

- [ ] **Step 5: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 6: Commit**

```powershell
git add src/Component/TriMesh.h src/Component/TriMesh.cpp src/Scene/MainScene.h
git commit -m "feat: add showWireframe flag and render guard"
```

---

## Task 2: Controls-panel checkbox (ControlWindow)

**Files:**
- Modify: `src/Window/ControlWindow.cpp` (after the Render Mode block, ~line 102)

- [ ] **Step 1: Add the Wireframe checkbox**

Find the end of the Render Mode block:
```cpp
					if (ImGui::RadioButton("Per-Layer Opacity", &rm, 3))
						targetScene->SetRenderMode(RenderMode::PerLayerOpacity);
				}
```
Add immediately after the closing brace `}`:
```cpp

				bool wf = targetScene->GetShowWireframe();
				if (ImGui::Checkbox("Wireframe", &wf))
					targetScene->SetShowWireframe(wf);
```

- [ ] **Step 2: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 3: Commit**

```powershell
git add src/Window/ControlWindow.cpp
git commit -m "feat: Wireframe show/hide checkbox in Controls panel"
```

---

## Task 3: Manual verification

**Files:** none (runtime verification)

- [ ] **Step 1: Launch the built app** (Release x64, e.g. `.\build\Releasex64\cg-gui.exe`).

- [ ] **Step 2:** Confirm the model wireframe (gray edge overlay) is visible on startup — default ON, unchanged from before.

- [ ] **Step 3:** In the Controls panel, untick **Wireframe** → the edge overlay disappears; the solid model, textures, and selection highlights still render normally.

- [ ] **Step 4:** Re-tick **Wireframe** → the overlay returns.

- [ ] **Step 5:** Confirm toggling has no effect on Save/Load (the flag is not written to the patch JSON).

---

## Self-Review (completed during authoring)

- **Spec coverage:** TriMesh flag + render guard (Task 1), MainScene passthrough (Task 1), ControlWindow checkbox (Task 2), default-ON + non-persistence + manual verification (Task 3). Every spec requirement maps to a task. ✅
- **Scope:** No line width/color, no per-layer wireframe, no persistence — matches the spec's Out-of-Scope. ✅
- **Type consistency:** `showWireframe` (member), `GetShowWireframe()`/`SetShowWireframe(bool)` used identically across TriMesh and MainScene; ControlWindow calls the MainScene accessors. ✅
- **Placeholders:** none — every code step has complete code. ✅

# Model Wireframe Toggle — Design Spec

**Date:** 2026-06-07
**Context:** The model wireframe (gray edge overlay covering the whole mesh) is currently drawn unconditionally. Add a UI toggle to show/hide it.

---

## Goal

A checkbox in the Controls panel that shows/hides the full-model wireframe edge overlay. Default ON (matches current behavior). This is a runtime view setting only — NOT persisted to any save file; reopening the app returns to the default (ON).

"Wireframe" here means the existing gray edge overlay drawn for the whole model in `TriMesh::Render` (the `programLine` / `wVAO` / `GL_LINES` block, `TriMesh.cpp:203-218`). It does not affect selection highlights, ring overlays, or the UV editing wireframe.

---

## Out of Scope (YAGNI)

- Line width / line color controls.
- Per-layer or per-selection wireframe.
- Persistence to the JSON patch file or any settings file.

---

## Changes (3 touch points)

### 1. `TriMesh` (`src/Component/TriMesh.{h,cpp}`)

- Add member: `bool showWireframe = true;`
- Add methods: `void SetShowWireframe(bool b);` and `bool GetShowWireframe() const;`
- Wrap the wireframe draw block (`TriMesh.cpp:203-218`, the `#pragma region Wireframe Rendering` section that ends with `glDrawArrays(GL_LINES, 0, this->n_edges() * 2);`) in `if (showWireframe) { ... }` so the lines are only drawn when enabled.

### 2. `MainScene` (`src/Scene/MainScene.{h,cpp}`)

Passthrough to the mesh, mirroring the existing `GetRenderMode`/`SetRenderMode` accessor style:
- `void SetShowWireframe(bool b) { mesh->SetShowWireframe(b); }`
- `bool GetShowWireframe() const { return mesh->GetShowWireframe(); }`

(May be inline in the header like `GetRenderMode`/`SetRenderMode`.)

### 3. `ControlWindow` (`src/Window/ControlWindow.cpp`)

In the Controls panel, immediately after the "Render Mode" radio-button block (after the closing brace of that scope, around line 102), add:

```cpp
				bool wf = targetScene->GetShowWireframe();
				if (ImGui::Checkbox("Wireframe", &wf))
					targetScene->SetShowWireframe(wf);
```

(Match the surrounding tab indentation.)

---

## Verification

Build + manual:
1. App launches with wireframe visible (default ON) — unchanged from current behavior.
2. Untick **Wireframe** → edge overlay disappears; solid model + textures + selection highlights still render normally.
3. Re-tick → wireframe returns.
4. Toggle has no effect on save/load (it is not written to the patch JSON).

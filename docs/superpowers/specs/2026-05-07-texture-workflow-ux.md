# Texture Workflow UX Redesign

**Date:** 2026-05-07  
**Scope:** UI/UX upgrade — UV parameterization + texture loading flow

---

## 1. Goals

Replace the scattered global buttons (Load Texture, weight radio, Confirm UV) with a single entry point that opens a focused floating workflow window. The window guides the user through: load texture → pick weight → confirm or discard.

---

## 2. Entry Point — `+ New Texture` Button

**Location:** Control Window, replacing the current `Load Texture` button.  
Moved out of the UV Actions group; the remaining global buttons are `Save Patch`, `Load Patch`, `Clear All UVs`.

**Enabled condition:** `selector->GetMode() == MultiSelect && !selector->GetSelectedFaces().empty()`  
Otherwise: `ImGui::BeginDisabled()` wraps the button.

Clicking opens the Texture Workflow window (`showWorkflow = true`).

---

## 3. Texture Workflow Window

A floating `ImGui::Begin` window, conditionally rendered when `showWorkflow == true`.  
Does **not** lock the background — the 3D scene remains interactive.

Flags: `ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking`  
The window has an [X] close button; closing it triggers the Discard confirmation modal (same as the Discard button).

### 3.1 State

Stored in `ControlWindow` (or a plain struct inside it):

```cpp
bool        showWorkflow     = false;
GLuint      pendingTexID     = 0;       // 0 = no texture loaded
std::string pendingTexPath;
int         pendingWeight    = -1;      // -1 = none, 0=Uniform 1=Cot 2=MV
bool        showDiscardModal = false;
```

### 3.2 Layout (three phases)

| pendingTexID | pendingWeight | What is shown |
|---|---|---|
| 0 | — | Empty canvas + `[Load Texture]` |
| >0 | -1 | Canvas (texture + UV wireframe) + weight buttons + `[Confirm]`(disabled) + `[Discard]` |
| >0 | ≥0 | Canvas (texture + UV wireframe) + weight buttons (one selected) + `[Confirm]`(enabled) + `[Discard]` |

**Canvas:** reuses the existing UV Preview draw logic (`ImDrawList::AddImage` for texture background, `AddTriangle` for UV wireframe). Size fills the available window width as a square.

**`[Load Texture]`:** calls the existing `targetScene->LoadTexture()` path; on success stores the returned `texID` and path into `pendingTexID` / `pendingTexPath`, binds it to the mesh for preview.

**Weight buttons:** `ImGui::RadioButton` for Uniform / Cotangent / MeanValue, **no default** (`pendingWeight` starts at -1, so none is pre-selected). Changing the selection immediately calls `targetScene->Parameterize((UVMapper::Weight)pendingWeight)` and updates the canvas.

**`[Confirm]`:** enabled only when `pendingWeight >= 0`. Calls `targetScene->ConfirmUV()`, resets all pending state, sets `showWorkflow = false`.

**`[Discard]`:** sets `showDiscardModal = true`.

---

## 4. Discard Confirmation Modal

Triggered by: clicking `[Discard]`, or closing the workflow window via [X].

```
┌─ 放棄這次設定？ ────────────────────┐
│  已載入的 texture 和 UV 將被清除    │
│                                    │
│       [Cancel]      [Discard]      │
└────────────────────────────────────┘
```

Implemented with `ImGui::OpenPopup("DiscardWorkflow?")` + `ImGui::BeginPopupModal`.

- **Cancel:** closes modal, workflow window stays open.
- **Discard:** calls `targetScene->ClearUVs()`, resets all pending state (`pendingTexID = 0`, `pendingWeight = -1`, `pendingTexPath = ""`), sets `showWorkflow = false`, closes modal.

---

## 5. Control Window Changes

**Removed from Control Window:**
- `Load Texture` button
- Weight radio buttons (Uniform / Cotangent / MeanValue)
- `Confirm UV` button

**Added:**
- `+ New Texture` button (with `BeginDisabled` guard)

**Unchanged:** `Save Patch`, `Load Patch`, `Clear All UVs`, selection mode radio, camera mode, color pickers, `Load Model`.

---

## 6. Removed — Standalone UV Preview Window

The always-visible `ImGui::Begin("UV Preview")` block is removed. Its canvas logic moves into the Texture Workflow window (section 3.2).

---

## 7. Out of Scope

- Resizing or repositioning the workflow window beyond ImGui defaults
- Multiple simultaneous workflow sessions
- Undo/redo

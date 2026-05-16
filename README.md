# OpenGL Project 3 - UV Texture Mapping Editor

This system is mainly used for two things:

- Selecting regions of a 3D mesh and computing UV parameterisation for them
- Painting textures onto those regions, stacking multiple layers, and blending them

---

## 1. Navigating the 3D View

Two camera modes are available. Switch between them in the **Controls** panel.

**Orbit mode** (default)
- Right-drag: rotate around the model
- Scroll wheel: zoom in / out

**First-person mode**
- Right-drag: look around
- W / A / S / D: move forward / left / back / right
- Q / E: move down / up

---

## 2. Selecting Faces

Three selection modes are available in the **Controls** panel.

| Mode | Behaviour |
|------|-----------|
| Face | Click to highlight the single nearest face |
| Vertex | Click to highlight the nearest vertex on the hit face |
| MultiSelect | Click to grow or shrink a connected face region |

**MultiSelect rules**
- Adding a face requires it to share an edge with the current selection
- Removing a face preserves connectivity — the remaining region stays in one piece
- The selection boundary is shown as a highlighted outline

> MultiSelect must be active with at least one face selected before you can open the texture workflow.

---

## 3. Applying a Texture Patch

The full workflow lives in the **Texture Workflow** window, which opens when you click **+ New Texture**.

### Step 1 — Select faces

Use MultiSelect to highlight the region you want to texture.

### Step 2 — Open the workflow

Click **+ New Texture** in the Controls panel.

### Step 3 — Choose a parameterisation weight

Pick a weighting method with the radio buttons at the bottom of the window:

| Weight | Characteristic |
|--------|----------------|
| MeanValue | Smooth, low distortion, good general choice |
| Uniform | Fast, may distort shapes |
| Cotangent | Angle-preserving, best for near-flat surfaces |
| Custom | Preserves the current vertex positions; drag freely |

Switching weight recomputes the UV immediately.

### Step 4 — Load a texture

Click **Load Texture** and select an image file. The UV wireframe overlays on the texture in the canvas.

### Step 5 — Adjust the UV

**Transform controls** (visible once texture is loaded):

| Control | Effect |
|---------|--------|
| Rotation (deg) | Rotate the UV patch around its centroid |
| Translation | Shift the patch in UV space |
| Scale | Uniform scale around the centroid |
| Flip H / Flip V | Mirror horizontally or vertically |
| Reset Transform | Return all fields to neutral |

**Canvas interaction:**
- Scroll to zoom in/out (mouse-centred)
- Hover over a vertex to highlight it; click-drag to move it
- In non-Custom modes only boundary vertices are draggable; interior re-solves automatically

### Step 6 — Confirm

Click **Confirm** to freeze the patch as a new layer.  
Click **Discard** to cancel without saving.

---

## 4. Managing Layers

Switch to the **Layers** tab to see all confirmed texture patches.

**Reorder:** Drag the `==` handle on the left of any layer row to change its draw order.

**Delete:** Click `[Delete]` on the right of a layer row.

**Re-edit:** Click a layer row to reopen it in the Texture Workflow window. On confirm, choose:
- **Replace Layer** — overwrite the existing layer
- **Add as New** — keep the original and create a second layer

---

## 5. Render Modes

Three modes are available in the **Controls** panel:

| Mode | Effect |
|------|--------|
| Opaque | Each layer is drawn fully opaque, back to front |
| Blend | Texture alpha is preserved; layers blend naturally |
| Two-Pass Blend | Overlapping layers are averaged; non-overlapping areas appear at full opacity |

---

## 6. Saving and Loading

**Save UV Patch** — saves all current layers (UV coordinates, texture paths, transforms) to a JSON file.

**Load UV Patch** — restores layers from a previously saved JSON file. Textures are reloaded from their original paths.

**Clear UVs** — removes all layers and resets the UV state.

---

## 7. Loading a Different Model

Click **Load Model** in the Controls panel and select an `.obj` file. All current UV layers are cleared on load.

---

## Quick Start

1. Load a model with **Load Model**
2. Switch to **MultiSelect** and click faces to build a selection
3. Click **+ New Texture**
4. Pick a weight (MeanValue is a good default)
5. Click **Load Texture** and choose an image
6. Adjust transforms until the texture sits correctly on the mesh
7. Click **Confirm**
8. Repeat for additional regions
9. Try **Two-Pass Blend** render mode to see how layers interact
10. Click **Save UV Patch** to save your work

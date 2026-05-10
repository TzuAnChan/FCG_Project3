# UV Canvas Scroll-to-Zoom — Design Spec

**Date:** 2026-05-10  
**Feature:** Mouse-centered scroll-to-zoom on the Texture Workflow UV canvas

---

## Overview

The UV preview canvas gains scroll-to-zoom: scrolling the mouse wheel while hovering over the canvas zooms in/out, centered on the mouse cursor. All canvas content (background texture, mesh wireframe, hover/drag vertex circles) scales and clips correctly. Minimum zoom is 100% (fit-to-canvas), and releasing zoom back to 100% auto-resets the view to the original position.

---

## Scope

| In scope | Out of scope |
|----------|-------------|
| Scroll-to-zoom centered on mouse | Pan by dragging canvas background |
| Zoom affects texture, wireframe, vertex circles | Zoom on frozen layer previews |
| Clip content to canvas rect | Minimap / overview |
| Auto-reset to 100% when zooming out fully | Zoom level indicator UI |

---

## Architecture

Pure `ControlWindow` internal state — no changes to `MainScene`, `UVMapper`, or `TriMesh`.

### New member variables (`ControlWindow.h`)

```cpp
float     zoomScale = 1.0f;          // 1.0 = 100% (minimum), max 10.0
glm::vec2 panOffset = {0.0f, 0.0f}; // UV coordinate at canvas top-left corner
```

### Coordinate conversion formulas

All UV↔Screen conversions inside the canvas block use these:

```
// UV → Screen
sx = canvasPos.x + (uv.x - panOffset.x) * size * zoomScale
sy = canvasPos.y + (uv.y - panOffset.y) * size * zoomScale

// Screen → UV (used when dragging a vertex)
uv.x = panOffset.x + (mouse.x - canvasPos.x) / (size * zoomScale)
uv.y = panOffset.y + (mouse.y - canvasPos.y) / (size * zoomScale)
```

---

## Rendering Changes (`ControlWindow.cpp`)

### Clip rect

Wrap all canvas DrawList calls in:
```cpp
dl->PushClipRect(canvasPos, canvasEnd, true);
// ... all AddImage, AddTriangle, AddCircle, AddCircleFilled calls ...
dl->PopClipRect();
```

### Background texture (`AddImage`)

Compute zoomed image corners from UV (0,0) and (1,1):
```cpp
ImVec2 imgMin(canvasPos.x + (0.0f - panOffset.x) * size * zoomScale,
              canvasPos.y + (0.0f - panOffset.y) * size * zoomScale);
ImVec2 imgMax(canvasPos.x + (1.0f - panOffset.x) * size * zoomScale,
              canvasPos.y + (1.0f - panOffset.y) * size * zoomScale);
dl->AddImage((ImTextureID)(intptr_t)pendingTexID, imgMin, imgMax);
```

### Mesh wireframe triangles

Replace `canvasPos.x + uv.x * size` with the UV→Screen formula for all three vertices of each triangle.

### Vertex circles (hover / drag)

Same UV→Screen formula for `sx`, `sy`. Radius stays fixed at 6px (screen space).

### Hover detection

Same 8px threshold. `sx`, `sy` computed with new formula — zoomed-in vertices have larger screen spacing, making hover easier.

### Drag (Screen → UV)

Replace `(mouse.x - canvasPos.x) / size` with `panOffset.x + (mouse.x - canvasPos.x) / (size * zoomScale)`. UV result still clamped to [0, 1].

---

## Scroll Event Handling (`ControlWindow.cpp`)

Placed inside the `pendingTexID != 0` block, after the InvisibleButton interaction section:

```cpp
if (ImGui::IsItemHovered()) {
    float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.0f) {
        float oldZoom = zoomScale;
        zoomScale *= (wheel > 0.0f ? 1.15f : 1.0f / 1.15f);
        zoomScale = glm::clamp(zoomScale, 1.0f, 10.0f);

        if (zoomScale <= 1.0f) {
            panOffset = {0.0f, 0.0f};
        } else {
            // Keep the UV point under the mouse stationary
            ImVec2 mouse = ImGui::GetMousePos();
            float uvX = panOffset.x + (mouse.x - canvasPos.x) / (size * oldZoom);
            float uvY = panOffset.y + (mouse.y - canvasPos.y) / (size * oldZoom);
            panOffset.x = uvX - (mouse.x - canvasPos.x) / (size * zoomScale);
            panOffset.y = uvY - (mouse.y - canvasPos.y) / (size * zoomScale);

            // Clamp: prevent scrolling past the UV [0,1] boundary
            float maxOff = 1.0f - 1.0f / zoomScale;
            panOffset.x = glm::clamp(panOffset.x, 0.0f, maxOff);
            panOffset.y = glm::clamp(panOffset.y, 0.0f, maxOff);
        }
    }
}
```

**`maxOff` derivation:** At `panOffset = maxOff`, the right/bottom canvas edge maps exactly to UV = 1.0. Any larger offset would show empty space beyond the UV boundary.

**Zoom step:** ×1.15 per scroll tick (≈ 6 ticks to reach 2×).  
**Zoom range:** [1.0, 10.0].

---

## State Reset

Add `zoomScale = 1.0f; panOffset = {0.0f, 0.0f};` to every workflow close path:

| Path | Location |
|------|----------|
| `+ New Texture` button | After `showWorkflow = true` |
| `doReEdit` lambda | End of lambda |
| Discard button | Inside Discard handler |
| Discard → re-edit | After `ReEditLayer` call |
| Confirm (new layer) | After `showWorkflow = false` |
| Replace Layer | After `showWorkflow = false` |
| Add as New | After `showWorkflow = false` |

---

## Data Flow Summary

```
User scrolls over canvas
  → ImGui::GetIO().MouseWheel != 0
  → Compute UV under mouse with old zoomScale
  → Update zoomScale (×1.15 or ÷1.15), clamp [1, 10]
  → If zoomScale == 1.0: reset panOffset to (0,0)
  → Else: recompute panOffset so UV under mouse stays fixed; clamp panOffset
  → Next frame: all UV→Screen conversions use new zoomScale + panOffset
  → Canvas shows zoomed/panned view; clip rect hides content outside canvas border
```

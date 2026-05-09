# Two-Pass Alpha Blend — Design Spec

**Date:** 2026-05-09  
**Status:** Approved

---

## Motivation

UV parameterisation at patch boundaries produces distortion. In practice, multiple patches overlap at edges to compensate. In the overlap region each layer should contribute equally (`alpha = 1/N`); in non-overlapping regions `alpha = 1.0`. The current `Blend` mode uses `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA` with a fixed per-layer alpha, which cannot achieve per-pixel equal weighting.

---

## Overview

A new `RenderMode::TwoPassBlend` is added (alongside the existing `Opaque` and `Blend`). When active, the frozen layer rendering is replaced by a three-pass pipeline that computes per-pixel coverage counts and accumulates weighted colours into an FBO before compositing onto the default framebuffer.

---

## Changes at a Glance

| Component | Change |
|---|---|
| `RenderMode` enum | Add `TwoPassBlend = 2` |
| `TriMesh` | Add `countFBO/countTex`, `accumFBO/accumTex`; new FBO management methods; `Render()` TwoPassBlend branch |
| `MainScene::OnResize` | Call `mesh->ResizeTwoPassFBOs(w, h)` |
| Shaders | `mesh_uv_count.vp/.fp`, `mesh_uv_accum.fp`, `mesh_uv_composite.fp` |
| `ControlWindow` | Add third RadioButton `"Two-Pass Blend"` to Render Mode section |

---

## RenderMode Enum

```cpp
enum class RenderMode { Opaque, Blend, TwoPassBlend };
```

Integer mapping: `Opaque=0`, `Blend=1`, `TwoPassBlend=2`. ControlWindow `rm` int maps directly.

---

## FBO Management (`TriMesh`)

### New GPU Resources

```cpp
GLuint countFBO = 0;
GLuint countTex = 0;   // GL_R32I — integer, one channel, per-pixel layer count
GLuint accumFBO = 0;
GLuint accumTex = 0;   // GL_RGBA16F — float, accumulated weighted colour
int    fboWidth  = 0;
int    fboHeight = 0;
```

### `CreateTwoPassFBOs(int w, int h)`

Called at initialisation and on resize:

1. Delete existing FBOs/textures if `fboWidth != 0`.
2. Create `countTex`: `GL_R32I`, size `w×h`, `GL_NEAREST` filter, no mipmap.
3. Create `countFBO`, attach `countTex` to `GL_COLOR_ATTACHMENT0`.
4. Create `accumTex`: `GL_RGBA16F`, size `w×h`, `GL_NEAREST` filter.
5. Create `accumFBO`, attach `accumTex` to `GL_COLOR_ATTACHMENT0`.
6. Store `fboWidth = w`, `fboHeight = h`.

### `ResizeTwoPassFBOs(int w, int h)`

Calls `CreateTwoPassFBOs(w, h)` (which deletes old resources first).

---

## Three-Pass Rendering Pipeline

Triggered inside `TriMesh::Render()` when `mode == RenderMode::TwoPassBlend` and there is at least one visible frozen layer. If no visible layer exists, fall through to Opaque behaviour.

### Pass 1 — Count Pass

**Target:** `countFBO`  
**Shader:** `mesh_uv_count.vp` / `mesh_uv_count.fp`

```
glBindFramebuffer(GL_FRAMEBUFFER, countFBO)
glClearBufferiv(GL_COLOR, 0, {0,0,0,0})       // clear count to 0
glColorMask(false, false, false, false)        // suppress colour writes
glDepthFunc(GL_LEQUAL)
glEnable(GL_POLYGON_OFFSET_FILL)
glPolygonOffset(-1.0f, -1.0f)

glUseProgram(programCount)
glBindImageTexture(0, countTex, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32I)

for each visible frozen layer:
    bind layer VAO
    glDrawArrays(GL_TRIANGLES, 0, n_faces * 3)

glColorMask(true, true, true, true)           // restore
```

**`mesh_uv_count.vp`** — identical to `mesh_uv_frozen.vp` (passes position, normal, texCoord).

**`mesh_uv_count.fp`:**
```glsl
#version 430
layout(r32i, binding = 0) uniform iimage2D countImage;
in vec2 fragTexCoord;

void main() {
    if (fragTexCoord.x < 0.0) discard;
    imageAtomicAdd(countImage, ivec2(gl_FragCoord.xy), 1);
}
```

---

### Pass 2 — Accumulate Pass

**Target:** `accumFBO`  
**Shader:** `mesh_uv_frozen.vp` / `mesh_uv_accum.fp`  
**Blend:** `GL_ONE, GL_ONE` (additive)

```
glBindFramebuffer(GL_FRAMEBUFFER, accumFBO)
glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT)
glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT)  // wait for Pass 1 writes

glEnable(GL_BLEND)
glBlendFunc(GL_ONE, GL_ONE)
glDepthFunc(GL_LEQUAL)
glPolygonOffset(-1.0f, -1.0f)                       // already enabled

glUseProgram(programAccum)
// bind countTex as uniform isampler2D

for each visible frozen layer:
    bind layer VAO
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, layer.texID)
    glDrawArrays(GL_TRIANGLES, 0, n_faces * 3)

glDisable(GL_BLEND)
```

**`mesh_uv_accum.fp`:**
```glsl
#version 430
uniform sampler2D  texSampler;
uniform isampler2D countTex;
in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;
out vec4 fragColor;

void main() {
    if (fragTexCoord.x < 0.0) discard;
    int count = texelFetch(countTex, ivec2(gl_FragCoord.xy), 0).r;
    if (count <= 0) discard;
    vec4 texColor = texture(texSampler, fragTexCoord);
    float diff = max(0.0, dot(normalize(vVaryingNormal), normalize(vVaryingLightDir)));
    vec4 lit = diff * texColor + vec4(0.1, 0.1, 0.1, 0.0);
    fragColor = lit / float(count);   // equal-weight contribution
}
```

Result in `accumTex`: each pixel holds the weighted average of all covering layers' lit colours.

---

### Pass 3 — Composite Pass

**Target:** default framebuffer (Phong already rendered)  
**Geometry:** `sVAO` (the main mesh VAO — reused, no extra geometry needed)  
**Shader:** `mesh_uv_frozen.vp` / `mesh_uv_composite.fp`  
**Blend:** `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA` (alpha=1 where UV covers → fully replaces Phong)

```
glBindFramebuffer(GL_FRAMEBUFFER, 0)
glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT)   // ensure accumTex visible

glEnable(GL_BLEND)
glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
glDepthFunc(GL_LEQUAL)
glPolygonOffset(-1.0f, -1.0f)

glUseProgram(programComposite)
// bind countTex (isampler2D) + accumTex (sampler2D)

glBindVertexArray(sVAO)
glDrawArrays(GL_TRIANGLES, 0, n_faces * 3)

glDisable(GL_BLEND)
glDepthFunc(GL_LESS)
glDisable(GL_POLYGON_OFFSET_FILL)
```

**`mesh_uv_composite.fp`:**
```glsl
#version 430
uniform isampler2D countTex;
uniform sampler2D  accumTex;
out vec4 fragColor;

void main() {
    ivec2 coord = ivec2(gl_FragCoord.xy);
    int count = texelFetch(countTex, coord, 0).r;
    if (count == 0) discard;   // no UV here — let Phong show through
    fragColor = vec4(texelFetch(accumTex, coord, 0).rgb, 1.0);
}
```

Note: `texelFetch` is used throughout because `countTex` is an integer texture (`GL_R32I`) which cannot be sampled with `texture()`, and pixel-exact lookup via `gl_FragCoord` avoids the need for a `uScreenSize` uniform.

---

## ControlWindow Change

In the Render Mode radio-button group (Page 0), add a third option:

```cpp
int rm = (int)targetScene->GetRenderMode();
if (ImGui::RadioButton("Opaque",         &rm, 0)) targetScene->SetRenderMode(RenderMode::Opaque);
ImGui::SameLine();
if (ImGui::RadioButton("Blend",          &rm, 1)) targetScene->SetRenderMode(RenderMode::Blend);
ImGui::SameLine();
if (ImGui::RadioButton("Two-Pass Blend", &rm, 2)) targetScene->SetRenderMode(RenderMode::TwoPassBlend);
```

No other UI changes required.

---

## `TriMesh::Render()` Full Order (TwoPassBlend)

1. Phong solid pass (unchanged)
2. `glEnable(GL_POLYGON_OFFSET_FILL)` + offset `(-1,-1)`
3. **TwoPassBlend branch** (if `mode == TwoPassBlend` and visible layers exist):
   - Pass 1 → Count
   - Pass 2 → Accum
   - Pass 3 → Composite
4. Pending UV pass at offset `(-2,-2)` (unchanged — always above frozen layers)
5. `glDisable(GL_POLYGON_OFFSET_FILL)`
6. Wireframe pass (unchanged)

---

## New Shader Files

| File | Role |
|---|---|
| `res/shaders/mesh_uv_count.vp` | Copy of `mesh_uv_frozen.vp` |
| `res/shaders/mesh_uv_count.fp` | `imageAtomicAdd` to countImage |
| `res/shaders/mesh_uv_accum.fp` | `texColor / count`, additive accumulation (shares frozen.vp) |
| `res/shaders/mesh_uv_composite.fp` | Reads countTex + accumTex, discards or outputs (shares frozen.vp) |

---

## Memory Barrier Requirements

| Point | Barrier |
|---|---|
| Between Pass 1 and Pass 2 | `GL_SHADER_IMAGE_ACCESS_BARRIER_BIT` — ensures `imageAtomicAdd` results are visible to `texelFetch` |
| Between Pass 2 and Pass 3 | `GL_TEXTURE_FETCH_BARRIER_BIT` — ensures additive writes to `accumFBO` are visible to `texture()` in composite shader |

---

## Out of Scope

- Pending UV layer (current editing layer) is not included in the two-pass pipeline; it continues to use the existing `programUV` pass at offset `(-2,-2)`.
- The existing `Blend` mode is unchanged.
- No changes to `Selector`, `UVMapper`, `UVPatchStore`, or `Camera`.

# Two-Pass Alpha Blend Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add `RenderMode::TwoPassBlend` that renders frozen UV layers with per-pixel equal-weight alpha blending using a Count→Accum→Composite three-pass pipeline.

**Architecture:** Pass 1 writes per-pixel integer coverage counts into a `GL_R32I` FBO via `imageAtomicAdd`. Pass 2 accumulates each layer's lit colour divided by its count into a `GL_RGBA16F` FBO with additive blending (`GL_ONE, GL_ONE`). Pass 3 re-renders the mesh with the existing `sVAO` and reads both FBOs at `gl_FragCoord` to composite over the Phong base.

**Tech Stack:** C++17 · OpenGL 4.6 (GLEW) · GLSL 4.30 · GLFW · ImGui · OpenMesh · GLM

---

## File Map

| Action | Path |
|--------|------|
| Create | `res/shaders/mesh_uv_count.vp` |
| Create | `res/shaders/mesh_uv_count.fp` |
| Create | `res/shaders/mesh_uv_accum.fp` |
| Create | `res/shaders/mesh_uv_composite.fp` |
| Modify | `src/Component/TriMesh.h` |
| Modify | `src/Component/TriMesh.cpp` |
| Modify | `src/Scene/MainScene.cpp` |
| Modify | `src/Window/ControlWindow.cpp` |

---

## Task 1: Create the four shader files

**Files:**
- Create: `res/shaders/mesh_uv_count.vp`
- Create: `res/shaders/mesh_uv_count.fp`
- Create: `res/shaders/mesh_uv_accum.fp`
- Create: `res/shaders/mesh_uv_composite.fp`

- [ ] **Step 1: Create `res/shaders/mesh_uv_count.vp`**

This is identical to `mesh_uv_frozen.vp` — it transforms the frozen layer mesh geometry and passes UV + lighting info through.

```glsl
#version 430

layout(location = 0) in vec3 vPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 vTexCoord;

vec3 vLightPosition = vec3(0, 10, 50);

uniform MatVP {
    mat4 View;
    mat4 Projection;
};
uniform mat4 Model;

out vec2 fragTexCoord;
out vec3 vVaryingNormal;
out vec3 vVaryingLightDir;

void main(void)
{
    mat4 MVP = Projection * View * Model;
    mat4 MV  = View * Model;

    mat3 normalMatrix = mat3(MV);
    vVaryingNormal = normalMatrix * vertexNormal;

    vec4 vPosition4  = MV * vec4(vPosition, 1);
    vec3 vPosition3  = vPosition4.xyz / vPosition4.w;
    vVaryingLightDir = normalize(vLightPosition - vPosition3);

    fragTexCoord = vTexCoord;
    gl_Position  = MVP * vec4(vPosition, 1);
}
```

- [ ] **Step 2: Create `res/shaders/mesh_uv_count.fp`**

Discards fragments without UV (`texCoord.x < 0`), then atomically increments the per-pixel count. No colour output — `glColorMask(false,…)` is set by the caller.

```glsl
#version 430

layout(r32i, binding = 0) uniform iimage2D countImage;

in vec2 fragTexCoord;

void main()
{
    if (fragTexCoord.x < 0.0) discard;
    imageAtomicAdd(countImage, ivec2(gl_FragCoord.xy), 1);
}
```

- [ ] **Step 3: Create `res/shaders/mesh_uv_accum.fp`**

Reads the count for this pixel and outputs `litColour / count`. The caller sets `GL_ONE, GL_ONE` additive blending, so multiple layers accumulate to the equal-weight average.

```glsl
#version 430

uniform sampler2D  texSampler;
uniform isampler2D countTex;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;

out vec4 fragColor;

void main()
{
    if (fragTexCoord.x < 0.0) discard;
    int count = texelFetch(countTex, ivec2(gl_FragCoord.xy), 0).r;
    if (count <= 0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord);
    float diff = max(0.0, dot(normalize(vVaryingNormal), normalize(vVaryingLightDir)));
    vec4 lit = diff * texColor + vec4(0.1, 0.1, 0.1, 0.0);
    fragColor = lit / float(count);
}
```

- [ ] **Step 4: Create `res/shaders/mesh_uv_composite.fp`**

Reads the count and accumulated colour at the exact pixel. Discards where no UV layer covers (letting the Phong base show through). Where covered, outputs the averaged colour at full alpha (replacing Phong).

```glsl
#version 430

uniform isampler2D countTex;
uniform sampler2D  accumTex;

out vec4 fragColor;

void main()
{
    ivec2 coord = ivec2(gl_FragCoord.xy);
    int count = texelFetch(countTex, coord, 0).r;
    if (count == 0) discard;
    fragColor = vec4(texelFetch(accumTex, coord, 0).rgb, 1.0);
}
```

Note: `texelFetch` is used because `countTex` is `GL_R32I` (integer texture), which cannot be sampled with `texture()`. Using `gl_FragCoord` directly avoids needing a screen-size uniform.

---

## Task 2: Extend `RenderMode` enum and `TriMesh.h`

**Files:**
- Modify: `src/Component/TriMesh.h`

- [ ] **Step 1: Add `TwoPassBlend` to the enum**

In `src/Component/TriMesh.h`, find:
```cpp
enum class RenderMode { Opaque, Blend };
```
Replace with:
```cpp
enum class RenderMode { Opaque, Blend, TwoPassBlend };
```

- [ ] **Step 2: Add new GPU resource members to `TriMesh`**

In the `private:` section of `class TriMesh`, after the existing `/* Frozen UV layers */` block, add:

```cpp
/* Two-Pass Blend resources */
GLuint countFBO = 0;
GLuint countTex = 0;   // GL_R32I — per-pixel layer count
GLuint accumFBO = 0;
GLuint accumTex = 0;   // GL_RGBA16F — accumulated weighted colour
int    fboWidth  = 0;
int    fboHeight = 0;

GLuint programCount;
GLuint countMatVPID;
GLuint countModelID;

GLuint programAccum;
GLuint accumMatVPID;
GLuint accumModelID;
GLuint accumTexSamplerID;
GLuint accumCountTexID;

GLuint programComposite;
GLuint compositeMatVPID;
GLuint compositeModelID;
GLuint compositeCountTexID;
GLuint compositeAccumTexID;
```

- [ ] **Step 3: Declare the two new FBO methods**

In the `public:` section of `class TriMesh`, add:

```cpp
void CreateTwoPassFBOs(int w, int h);
void ResizeTwoPassFBOs(int w, int h);
```

---

## Task 3: Load shaders and implement FBO management in `TriMesh.cpp`

**Files:**
- Modify: `src/Component/TriMesh.cpp`

- [ ] **Step 1: Load the three new shader programs in `CreateBuffers()`**

In `TriMesh::CreateBuffers()`, after the existing `#pragma region Frozen UV Shader` block (around line 348), add a new region:

```cpp
#pragma region Two-Pass Blend Shaders
    // Count pass
    ShaderInfo shadersCount[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_count.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_count.fp" },
        { GL_NONE, NULL } };
    programCount = LoadShaders(shadersCount);
    glUseProgram(programCount);
    countMatVPID = glGetUniformBlockIndex(programCount, "MatVP");
    countModelID = glGetUniformLocation(programCount, "Model");
    glUniformBlockBinding(programCount, countMatVPID, 0);

    // Accum pass (shares frozen.vp)
    ShaderInfo shadersAccum[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_accum.fp" },
        { GL_NONE, NULL } };
    programAccum = LoadShaders(shadersAccum);
    glUseProgram(programAccum);
    accumMatVPID     = glGetUniformBlockIndex(programAccum, "MatVP");
    accumModelID     = glGetUniformLocation(programAccum, "Model");
    accumTexSamplerID = glGetUniformLocation(programAccum, "texSampler");
    accumCountTexID   = glGetUniformLocation(programAccum, "countTex");
    glUniform1i(accumTexSamplerID, 0);   // GL_TEXTURE0 = layer texture
    glUniform1i(accumCountTexID,   1);   // GL_TEXTURE1 = countTex
    glUniformBlockBinding(programAccum, accumMatVPID, 0);

    // Composite pass (shares frozen.vp)
    ShaderInfo shadersComposite[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_composite.fp" },
        { GL_NONE, NULL } };
    programComposite = LoadShaders(shadersComposite);
    glUseProgram(programComposite);
    compositeMatVPID    = glGetUniformBlockIndex(programComposite, "MatVP");
    compositeModelID    = glGetUniformLocation(programComposite, "Model");
    compositeCountTexID = glGetUniformLocation(programComposite, "countTex");
    compositeAccumTexID = glGetUniformLocation(programComposite, "accumTex");
    glUniform1i(compositeCountTexID, 0);  // GL_TEXTURE0 = countTex
    glUniform1i(compositeAccumTexID, 1);  // GL_TEXTURE1 = accumTex
    glUniformBlockBinding(programComposite, compositeMatVPID, 0);
#pragma endregion
```

- [ ] **Step 2: Implement `CreateTwoPassFBOs(int w, int h)`**

Add this method after `ClearFrozenLayers()` in `TriMesh.cpp`:

```cpp
void TriMesh::CreateTwoPassFBOs(int w, int h)
{
    if (w <= 0 || h <= 0) return;

    // Delete old resources if they exist
    if (fboWidth != 0) {
        glDeleteFramebuffers(1, &countFBO);
        glDeleteTextures(1, &countTex);
        glDeleteFramebuffers(1, &accumFBO);
        glDeleteTextures(1, &accumTex);
    }

    // Count FBO (GL_R32I integer texture)
    glGenTextures(1, &countTex);
    glBindTexture(GL_TEXTURE_2D, countTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32I, w, h, 0, GL_RED_INTEGER, GL_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &countFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, countFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, countTex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Accum FBO (GL_RGBA16F float texture)
    glGenTextures(1, &accumTex);
    glBindTexture(GL_TEXTURE_2D, accumTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &accumFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, accumFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, accumTex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    fboWidth  = w;
    fboHeight = h;
}
```

- [ ] **Step 3: Implement `ResizeTwoPassFBOs(int w, int h)`**

```cpp
void TriMesh::ResizeTwoPassFBOs(int w, int h)
{
    CreateTwoPassFBOs(w, h);
}
```

---

## Task 4: Implement `TriMesh::Render()` TwoPassBlend branch

**Files:**
- Modify: `src/Component/TriMesh.cpp` — `Render()` method (lines 42–121)

- [ ] **Step 1: Replace the frozen-layer rendering block**

In `Render()`, find the existing frozen layer block:
```cpp
// Draw frozen layers (index 0 first, n-1 last → highest index on top)
{
    bool blend = (mode == RenderMode::Blend);
    if (blend) { ... }
    glDepthFunc(GL_LEQUAL);
    glUseProgram(programFrozen);
    ...
    if (blend) glDisable(GL_BLEND);
    glDepthFunc(GL_LESS);
}
```

Replace the entire `{ }` block with this new block that handles all three modes:

```cpp
// Draw frozen layers
{
    // Collect visible layers (used by all branches)
    std::vector<int> visIdx;
    for (int i = 0; i < (int)frozenLayers.size(); ++i)
        if (frozenLayers[i].visible) visIdx.push_back(i);

    if (mode == RenderMode::TwoPassBlend && !visIdx.empty()) {
        // ── Pass 1: Count ──────────────────────────────────────────────────
        glBindFramebuffer(GL_FRAMEBUFFER, countFBO);
        GLint zero[4] = { 0, 0, 0, 0 };
        glClearBufferiv(GL_COLOR, 0, zero);
        glDisable(GL_DEPTH_TEST);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

        glUseProgram(programCount);
        glUniformMatrix4fv(countModelID, 1, GL_FALSE, &model[0][0]);
        glBindImageTexture(0, countTex, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32I);

        for (int i : visIdx) {
            glBindVertexArray(frozenLayers[i].vao);
            glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
        }

        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        // ── Pass 2: Accum ──────────────────────────────────────────────────
        glBindFramebuffer(GL_FRAMEBUFFER, accumFBO);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);

        glUseProgram(programAccum);
        glUniformMatrix4fv(accumModelID, 1, GL_FALSE, &model[0][0]);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, countTex);

        for (int i : visIdx) {
            glBindVertexArray(frozenLayers[i].vao);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, frozenLayers[i].texID);
            glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
        }

        glDisable(GL_BLEND);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);

        // ── Pass 3: Composite ──────────────────────────────────────────────
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(programComposite);
        glUniformMatrix4fv(compositeModelID, 1, GL_FALSE, &model[0][0]);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, countTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, accumTex);

        glBindVertexArray(sVAO);
        glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);

        glDisable(GL_BLEND);
        glDepthFunc(GL_LESS);

        // Restore texture unit state
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);

    } else {
        // Opaque / Blend — existing behaviour
        bool blend = (mode == RenderMode::Blend);
        if (blend) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glDepthFunc(GL_LEQUAL);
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
        glDepthFunc(GL_LESS);
    }
}
```

---

## Task 5: Wire `MainScene` — FBO init and resize

**Files:**
- Modify: `src/Scene/MainScene.cpp`

- [ ] **Step 1: Call `CreateTwoPassFBOs` after mesh load in `LoadScene()`**

In `MainScene::LoadScene()`, after `mesh->LoadFromFile(...)`, add:

```cpp
{
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    mesh->CreateTwoPassFBOs(w, h);
}
```

Full context:
```cpp
mesh = new TriMesh();
mesh->LoadFromFile("./res/models/xyzrgb_dragon_100k.obj");

{
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    mesh->CreateTwoPassFBOs(w, h);
}

selector = new Selector();
```

- [ ] **Step 2: Call `CreateTwoPassFBOs` after mesh reload in `LoadModel()`**

In `MainScene::LoadModel()`, after `mesh->LoadFromFile(path)`, add the same block:

```cpp
mesh->LoadFromFile(path);

{
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    mesh->CreateTwoPassFBOs(w, h);
}
```

- [ ] **Step 3: Call `ResizeTwoPassFBOs` in `OnResize()`**

In `MainScene::OnResize(int width, int height)`, add after the existing `std::cout` line:

```cpp
void MainScene::OnResize(int width, int height)
{
    std::cout << "MainScene Resize: " << width << " " << height << std::endl;
    if (mesh) mesh->ResizeTwoPassFBOs(width, height);
}
```

---

## Task 6: Add `ControlWindow` RadioButton and verify

**Files:**
- Modify: `src/Window/ControlWindow.cpp`

- [ ] **Step 1: Add the third RadioButton**

In `ControlWindow::Display()`, find the existing Render Mode block:
```cpp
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

Replace with:
```cpp
ImGui::Text("Render Mode");
{
    int rm = (int)targetScene->GetRenderMode();
    if (ImGui::RadioButton("Opaque", &rm, 0))
        targetScene->SetRenderMode(RenderMode::Opaque);
    ImGui::SameLine();
    if (ImGui::RadioButton("Blend", &rm, 1))
        targetScene->SetRenderMode(RenderMode::Blend);
    ImGui::SameLine();
    if (ImGui::RadioButton("Two-Pass Blend", &rm, 2))
        targetScene->SetRenderMode(RenderMode::TwoPassBlend);
}
```

- [ ] **Step 2: Build the project**

Open the Visual Studio solution (or run CMake build) and build in Release or Debug. Fix any compile errors before proceeding.

Expected: build succeeds with no errors.

- [ ] **Step 3: Verify Opaque and Blend modes are unchanged**

Run the application, load a model, create two UV patches on the same or adjacent faces with different textures, and verify:
- `Opaque` mode: layers render as before, no transparency.
- `Blend` mode: layers render as before with alpha blending.

Expected: identical to pre-change behaviour.

- [ ] **Step 4: Verify Two-Pass Blend on non-overlapping patches**

Create two UV patches on completely separate, non-adjacent faces. Switch to `Two-Pass Blend`.

Expected: each patch shows at full brightness (alpha = 1, count = 1 everywhere). Phong shows through on faces with no UV. Visually identical to Opaque mode for these patches.

- [ ] **Step 5: Verify Two-Pass Blend on overlapping patches**

Create two UV patches that share some faces (overlap). Switch to `Two-Pass Blend`.

Expected: the overlapping region shows a 50/50 average of the two textures. Non-overlapping parts of each patch show at full brightness. Phong shows through where no layer covers.

- [ ] **Step 6: Verify window resize**

While in `Two-Pass Blend` mode with active patches, resize the window by dragging the title bar.

Expected: rendering remains correct — no flickering, no misaligned UV overlay, no GPU errors.

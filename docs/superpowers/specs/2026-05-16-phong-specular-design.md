# Texture Phong Specular — Design Spec

**Date:** 2026-05-16  
**Context:** P3 rubric — "配合光照與材質正常呈現" (30pt 貼圖正確性). Currently all texture shaders lack specular; only diffuse + fixed ambient 0.1 are computed.

---

## Goal

Add specular highlight to all three texture fragment shaders so textured rendering matches the quality of the base `DSPhong_Material.fp` Phong shader.

---

## Vertex Shader Changes (add view direction output)

Both `mesh_uv.vp` and `mesh_uv_frozen.vp` are identical and need the same change.

```glsl
// Add output declaration:
out vec3 vVaryingViewDir;

// Add in main(), after vPosition3 is computed:
vVaryingViewDir = normalize(-vPosition3);  // camera at origin in eye space
```

(`mesh_uv_count.vp` is also identical — add `vVaryingViewDir` there too so `mesh_uv_accum.fp` can use it.)

---

## Fragment Shader Changes

Same specular block added to all three fragment shaders.

### `mesh_uv.fp`, `mesh_uv_frozen.fp`, `mesh_uv_accum.fp`

Add input declaration:
```glsl
in vec3 vVaryingViewDir;
```

Replace the current lighting block in each shader with:

```glsl
vec3 N = normalize(vVaryingNormal);
vec3 L = normalize(vVaryingLightDir);
vec3 V = normalize(vVaryingViewDir);
vec3 R = normalize(reflect(-L, N));

float diff = max(0.0, dot(N, L));
float spec = 0.0;
if (diff > 0.0)
    spec = pow(max(0.0, dot(R, V)), 64.0);

// For mesh_uv.fp and mesh_uv_frozen.fp:
vFragColor.rgb = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
vFragColor.a   = 1.0;   // (mesh_uv_frozen.fp: keep existing uBlendMode alpha logic)

// For mesh_uv_accum.fp (keeps the /count normalisation):
vec3 lit = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
fragColor = vec4(lit, texColor.a) / float(count);
```

Specular intensity `0.35` and shininess `64.0` are chosen to be visible but not overwhelming on textured surfaces; adjust if needed after visual testing.

---

## Files Changed

| File | Change |
|------|--------|
| `res/shaders/mesh_uv.vp` | Add `vVaryingViewDir` output |
| `res/shaders/mesh_uv_frozen.vp` | Add `vVaryingViewDir` output |
| `res/shaders/mesh_uv_count.vp` | Add `vVaryingViewDir` output |
| `res/shaders/mesh_uv.fp` | Add specular |
| `res/shaders/mesh_uv_frozen.fp` | Add specular |
| `res/shaders/mesh_uv_accum.fp` | Add specular (keep `/count` division) |

No C++ changes required — all uniforms and attributes already exist.

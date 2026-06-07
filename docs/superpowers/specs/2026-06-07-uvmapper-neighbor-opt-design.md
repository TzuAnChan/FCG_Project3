# UVMapper `SolveInterior` Neighbor-Search Optimization — Design Spec

**Date:** 2026-06-07
**Context:** Selecting a region and pressing "+ New Texture" (or re-editing a layer) freezes the UI for a noticeable time. The freeze is the UV parameterization (`UVMapper::SolveInterior`), run synchronously on the UI thread. The dominant cost is an O(N×F) neighbor-search loop in the matrix assembly, not the linear solve.

---

## Goal

Make `SolveInterior` build the same linear system far faster by fixing the algorithmic hot spots, **without changing the resulting UVs** (beyond floating-point summation-order noise). No interface change; callers untouched.

Scope is the result-preserving algorithmic optimization only (option "A"): no solver swap, no background threading, no change to the weight formulas.

---

## Current Bottleneck (evidence)

In `src/Component/UVMapper.cpp`, `SolveInterior`:

1. **O(N×F) neighbor search** (lines ~174-197): for **each** interior vertex (N of them) it rescans the **entire** selected face set (F faces) to find which faces contain that vertex and collect its neighbors. Since N and F both scale with the selection, this is ~O(N²). Large selections → millions of iterations → the freeze.

2. **O(N) set membership check** (line ~295): `std::find(interiorVerts.begin(), interiorVerts.end(), vj)` does a linear scan over a `std::set`, inside the neighbor loop.

`Eigen::SparseLU` (lines ~305-309) is comparatively minor and is left unchanged.

---

## Changes (one file, one function: `UVMapper::SolveInterior`)

### Change 1 — Neighbor search via vertex-incident faces (the main win)

Replace the per-vertex full `faceSet` scan with OpenMesh's vertex→incident-face circulator (`cvf`/`vf`): for interior vertex `vi`, iterate only `vi`'s incident faces, keep those with `faceSet.count(face.idx()) > 0`, and collect the other two vertices of each kept face as neighbors.

- **Neighbor definition is unchanged:** "vertices that share a selected face with `vi`." The new method enumerates exactly the same set, but in O(degree) (~6 faces) per vertex instead of O(F).
- Net complexity: ~O(N) instead of ~O(N²).

### Change 2 — Set membership lookup

Replace `std::find(interiorVerts.begin(), interiorVerts.end(), vj) != interiorVerts.end()` with `interiorVerts.count(vj) > 0` (O(log N) on the `std::set`). Same result.

---

## Result Consistency

- The neighbor set, weight formulas (Uniform / Cotangent / MeanValue), and matrix structure are **mathematically identical** before and after.
- **Only possible difference:** neighbors are accumulated into `wSum` via an unordered container; changing how neighbors are gathered may change iteration order, so floating-point summation order can differ → differences at ULP scale (~1e-7). Not bit-for-bit identical, but numerically and visually equivalent.
- **Acceptance criterion:** for the same model + same selected faces + same weight, the per-vertex UV difference between the old and new code is **< 1e-5** (ideally near zero).

---

## Out of Scope (YAGNI)

- Swapping the linear solver (`SparseLU` stays).
- Moving the compute to a background thread / loading indicator.
- Changing the Cotangent / MeanValue weight math (their `find_halfedge` calls are already O(degree)).
- Touching `Compute` / `ResolveInterior` signatures or any caller.

---

## Verification

No automated test framework exists; verify manually:

1. **Correctness (primary):** Before changing code, capture the UVs for a fixed model + selection + weight (e.g. log or dump `pendingUV.uvs`). After the change, recompute for the identical selection/weight and confirm max per-vertex UV delta < 1e-5. Repeat for each weight mode (Uniform, Cotangent, MeanValue) and for `ResolveInterior` (re-edit path), since both go through `SolveInterior`.
2. **Performance:** On a large selected region, confirm the "+ New Texture" / weight-switch freeze is substantially reduced.
3. **Build:** Release x64 builds with 0 errors.

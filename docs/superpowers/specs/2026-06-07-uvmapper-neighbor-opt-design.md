# UVMapper `SolveInterior` Performance — Design Spec

**Date:** 2026-06-07 (updated 2026-06-08 with profiling results)
**Context:** Selecting a region and pressing "+ New Texture" (or re-editing a layer / switching weight) freezes the UI for a long time. The freeze is the UV parameterization (`UVMapper::SolveInterior`), run synchronously on the UI thread.

---

## Goal

Make `SolveInterior` assemble and solve the same linear system fast enough that the freeze disappears, **without changing the resulting UVs** (beyond floating-point noise < 1e-5). No interface change; callers untouched. No solver swap, no background threading, no change to weight formulas.

---

## Profiling (measured 2026-06-08)

Instrumented timing for a large selection (N = 33,761 interior vertices, 67,557 selected faces):

```
[SolveInterior] N=33761 | build=100871 ms  LU=279 ms  solve=10 ms
[Compute] faces=67557 boundary=37 | FindBoundary=172 ms  MapBoundary=0 ms  SolveInterior=101173 ms
```

**The matrix-assembly `build` phase is ~101 seconds; the actual linear solve (LU + solve) is ~0.3 s, and boundary finding is ~0.17 s.** The freeze is entirely in matrix assembly.

### Root cause of the slow build

The build loop fills `Eigen::SparseMatrix<double> A` with scattered `A.insert(r, c)` calls — fixed row `r`, varying column `c`. Eigen's `SparseMatrix` is column-major, so this is the worst-case insertion order: each `insert` into an already-touched column shifts existing elements, making assembly ~O(nnz²). With nnz ≈ 240k, that explodes to ~101 s.

The earlier hypothesis (the O(N×F) neighbor search) was **not** the dominant cost — confirmed because that optimization was already in the measured build and assembly was still 101 s.

---

## Changes (one file, one function: `UVMapper::SolveInterior`)

### Change 1 (PRIMARY) — assemble the matrix via triplets

Replace the per-element `A.insert(...)` pattern with the standard Eigen idiom: collect entries into a `std::vector<Eigen::Triplet<double>>` and build the matrix once with `A.setFromTriplets(triplets.begin(), triplets.end())`.

- Each `(r, c)` entry is inserted exactly once in the current code (diagonal `(r,r)=1.0`, and `(r, col)=-w` for interior neighbors), so the triplets have unique coordinates → `setFromTriplets` produces the **identical** matrix.
- Reserve the triplet vector (`triplets.reserve(N * 7)` as a rough per-row degree estimate) to avoid reallocations.
- Expected effect: ~101 s → tens of ms.

### Change 2 (SECONDARY, already implemented) — O(N) neighbor search

Already done on this branch (commit prior to this spec update): neighbor finding walks each interior vertex's incident faces (`cvf_iter`, filtered by `faceSet.count`) instead of rescanning the whole selected face set, and `std::find` over `interiorVerts` became `.count()`. Kept because it is correct, harmless, and the triplet-assembly loop still iterates neighbors. Not the dominant cost, but a legitimate cleanup.

---

## Result Consistency

- The matrix, right-hand sides (`bu`, `bv`), weight formulas, and solver are unchanged. `setFromTriplets` with unique coordinates yields the same matrix as the sequential `insert`s.
- Only floating-point summation order in `wSum` may differ (unordered neighbor accumulation), bounded by **< 1e-5** per-vertex UV difference.
- **Acceptance:** same model + same selection + same weight → max per-vertex UV delta < 1e-5 (ideally ~0), AND the large-selection freeze is gone (build drops from ~100 s to well under 1 s).

---

## Out of Scope (YAGNI)

- Swapping the linear solver (`SparseLU` stays — it was only ~0.3 s).
- Background threading / loading indicator.
- Changing Cotangent / MeanValue weight math.
- `FindBoundary` (172 ms — not worth touching now).
- Any signature / caller change.

---

## Verification

No automated test framework exists; verify manually:

1. **Performance (primary):** With the same large region, "+ New Texture" / weight-switch completes in well under a second instead of freezing for ~100 s. (A temporary timing log like the profiling above may be used to confirm `build` dropped, then removed.)
2. **Correctness:** For the same model + selection + weight, UVs match pre-change behavior (max per-vertex delta < 1e-5; visually identical unwrap). Check all three weights (Uniform, Cotangent, MeanValue) and the re-edit path (`ResolveInterior`).
3. **Build:** Release x64 builds with 0 errors.

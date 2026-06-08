# UVMapper SolveInterior `setFromTriplets` Assembly Fix — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Eliminate the ~100-second UI freeze when parameterizing a large region by assembling the sparse matrix in `UVMapper::SolveInterior` with `setFromTriplets` instead of scattered `A.insert()` calls — with identical UV results.

**Architecture:** The freeze is matrix assembly, not the solve (measured: build ≈ 101 s, LU+solve ≈ 0.3 s). Scattered `A.insert(r, c)` into a column-major `Eigen::SparseMatrix` is ~O(nnz²). Collect entries into a `std::vector<Eigen::Triplet<double>>` and build once via `A.setFromTriplets(...)`. Each (r,c) is unique, so the matrix is identical.

**Tech Stack:** C++17, Eigen (sparse), OpenMesh. Built with Visual Studio 2022 (MSBuild).

---

## Testing Note (read first)

No automated test framework. Verification is **build success** (Task 1, build-only agent OK) plus **manual GUI checks** for performance and correctness (Task 2, human only — a build-only agent cannot run the app).

### Build command

Run from `D:\CG_res\CG_P3\FCG_Project3`:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" cg-gui.sln /p:Configuration=Release /p:Platform=x64 -v:minimal
```

Expected: `Build succeeded.`, `0 Error(s)`.

**Indentation:** `src/` uses tabs. Match surrounding indentation.

---

## File Structure

| File | Responsibility | Change |
|------|----------------|--------|
| `src/Component/UVMapper.cpp` | UV parameterization solve | Assemble matrix `A` via triplets in `SolveInterior`; no other change |

No header / signature / caller changes. `Eigen::Triplet` is available via the existing `#include <Eigen/Sparse>`; `std::vector` is already used in this file.

---

## Task 1: Assemble the matrix with `setFromTriplets`

**Files:**
- Modify: `src/Component/UVMapper.cpp` (`SolveInterior`)

### Why this preserves results

The current code inserts each entry exactly once: the diagonal `(r,r)=1.0`, and `(r, m[vj.idx()]) = -w` for each interior neighbor (neighbor columns differ from `r` and from each other). All (r,c) pairs are unique, so collecting them as triplets and calling `setFromTriplets` (which would sum duplicates, but there are none) yields the identical matrix. RHS vectors `bu`/`bv`, weights, and the solver are untouched.

- [ ] **Step 1: Declare the triplet buffer next to `A`**

In `src/Component/UVMapper.cpp`, find:

```cpp
		//Build Eigen
		Eigen::SparseMatrix<double> A(N, N);
		Eigen::VectorXd bu(N), bv(N);
		bu.setZero();
		bv.setZero();
```

Replace with:

```cpp
		//Build Eigen
		Eigen::SparseMatrix<double> A(N, N);
		std::vector<Eigen::Triplet<double>> triplets;
		triplets.reserve(N * 7);   // ~1 diagonal + average interior-neighbor count per row
		Eigen::VectorXd bu(N), bv(N);
		bu.setZero();
		bv.setZero();
```

- [ ] **Step 2: Replace the diagonal insert**

Find:

```cpp
			int r = pair.second;
			A.insert(r, r) = 1.0;
			int idx = 0;
```

Replace with:

```cpp
			int r = pair.second;
			triplets.emplace_back(r, r, 1.0);
			int idx = 0;
```

- [ ] **Step 3: Replace the off-diagonal insert**

Find:

```cpp
				double w = wRaw[idx] / wSum;
				if (interiorVerts.count(vj) > 0)
					A.insert(r, m[vj.idx()]) -= w;
				else {
```

Replace with:

```cpp
				double w = wRaw[idx] / wSum;
				if (interiorVerts.count(vj) > 0)
					triplets.emplace_back(r, m[vj.idx()], -w);
				else {
```

(The original wrote `A.insert(...) -= w`, i.e. the value `-w`; the triplet stores `-w`. Same value.)

- [ ] **Step 4: Build `A` from the triplets before solving**

Find:

```cpp
		Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
		solver.compute(A);
```

Replace with:

```cpp
		A.setFromTriplets(triplets.begin(), triplets.end());

		Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
		solver.compute(A);
```

- [ ] **Step 5: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`.

- [ ] **Step 6: Commit**

```powershell
git add src/Component/UVMapper.cpp
git commit -m "perf: assemble SolveInterior matrix via setFromTriplets"
```

---

## Task 2: Manual verification (human, running the app)

**Files:** none (runtime verification). A build-only agent cannot do this.

- [ ] **Step 1: Performance**

Build and run the Release x64 exe. Select a large connected region (the one that previously froze for ~100 s), press **+ New Texture**. It should now complete in well under a second. Switching the weight (MeanValue / Uniform / Cotangent) should also be fast.

- [ ] **Step 2: Correctness — all weights**

With a region selected and a texture loaded, view the UV wireframe over the texture and cycle the weight radio buttons. For each, the UV layout should look the same as before this change (no garbled / collapsed / shifted unwrap).

- [ ] **Step 3: Correctness — re-edit path**

Confirm a layer, then re-edit it from the Layers tab (this path calls `SolveInterior` via `ResolveInterior`). The interior should re-solve and behave as before.

> Acceptance: large-selection freeze gone (≈100 s → sub-second), and UVs visually identical to pre-change behavior across all three weights and both the new-texture and re-edit paths (spec bound: max per-vertex delta < 1e-5; matrix is provably identical, so differences are ULP-scale).

---

## Self-Review (completed during authoring)

- **Spec coverage:** Change 1 (setFromTriplets) = Task 1 Steps 1-4; result-consistency reasoning = Task 1 "Why this preserves results"; performance + correctness (all weights + re-edit) verification = Task 2. Change 2 (neighbor search) was already implemented on this branch and is out of this plan's scope. ✅
- **Scope:** only matrix assembly in `SolveInterior`; no solver swap, no threading, no weight-formula change, no signature/caller change — matches spec Out-of-Scope. ✅
- **Placeholders:** none — exact before/after for all four edits. ✅
- **Consistency:** `Eigen::Triplet<double>` (via `<Eigen/Sparse>`), `triplets` buffer used in Steps 1-4 with matching name; `A.setFromTriplets` builds the same `A` the solver already consumes. The `interiorVerts.count(vj) > 0` anchor reflects the already-applied neighbor-opt edit. ✅

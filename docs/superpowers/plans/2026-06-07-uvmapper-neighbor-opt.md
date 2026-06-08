# UVMapper SolveInterior Neighbor-Search Optimization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make `UVMapper::SolveInterior` assemble the same linear system in ~O(N) instead of ~O(N²), eliminating the UI freeze on "+ New Texture" / weight-switch / layer re-edit, with no change to the resulting UVs.

**Architecture:** Two localized changes inside one function: (1) find each interior vertex's neighbors by walking only that vertex's incident faces (filtered to the selection) instead of rescanning the entire selected face set; (2) replace a linear `std::find` over a `std::set` with `count`. The neighbor set is identical by construction, so UVs are unchanged (bar floating-point summation-order noise < 1e-5).

**Tech Stack:** C++17, OpenMesh (half-edge mesh), Eigen (SparseLU). Built with Visual Studio 2022 (MSBuild).

---

## Testing Note (read first)

No automated test framework exists. Verification is **build success** (Task 1, can be done by a build-only agent) plus **manual GUI checks** for correctness and performance (Task 2, must be done by a human running the app — a build-only agent cannot drive the GUI).

### Build command

Run from `D:\CG_res\CG_P3\FCG_Project3`:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" cg-gui.sln /p:Configuration=Release /p:Platform=x64 -v:minimal
```

Expected on success: `Build succeeded.`, `0 Error(s)`.

**Indentation:** `src/` uses tabs. Match surrounding indentation.

---

## File Structure

| File | Responsibility | Change |
|------|----------------|--------|
| `src/Component/UVMapper.cpp` | UV parameterization solve | Optimize neighbor search + set lookup inside `SolveInterior`; nothing else |

No header changes, no signature changes, no caller changes.

---

## Task 1: Optimize neighbor search and set lookup in `SolveInterior`

**Files:**
- Modify: `src/Component/UVMapper.cpp` (`SolveInterior`, neighbor loop ~lines 174-197 and the membership check ~line 295)

### Why this preserves results

Old neighbors of `vi` = "other vertices of every **selected face that contains vi**." A face contains `vi` ⟺ `vi` is incident to that face. So that set equals "{faces incident to vi} ∩ {selected faces}", which is exactly what the new code iterates. Same neighbor set → same weights → same matrix → same solve. Only floating-point summation order may differ (unordered accumulation), bounded by the spec's < 1e-5 acceptance.

- [ ] **Step 1: Replace the O(N×F) neighbor search**

In `src/Component/UVMapper.cpp`, find this exact block (inside `for (auto pair : m) { ... }`):

```cpp
			std::unordered_set<VertexHandle> neighbors;
			VertexHandle vi = mesh->vertex_handle(pair.first);

			for (auto face : faceSet) {
				TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(mesh->face_handle(face));
				std::vector<VertexHandle> vhs = { *it++, *it++, *it };

				bool isTargetFace = false;
				for (auto vh : vhs) {
					if (vh == vi) {
						isTargetFace = true;
						break;
					}
				}

				if (isTargetFace) {
					for (auto vh : vhs) {
						if (vh != vi) {
							neighbors.insert(vh);
						}
					}
				}
			}
```

Replace it with:

```cpp
			std::unordered_set<VertexHandle> neighbors;
			VertexHandle vi = mesh->vertex_handle(pair.first);

			// Neighbors = vertices sharing a SELECTED face with vi. Walk only vi's
			// incident faces (O(degree)) and keep those in faceSet, instead of
			// scanning the whole selected face set (O(F)) for every vertex.
			for (TriMesh::ConstVertexFaceIter vf = mesh->cvf_iter(vi); vf.is_valid(); ++vf) {
				auto fh = *vf;
				if (faceSet.count(fh.idx()) == 0) continue;
				for (TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(fh); it.is_valid(); ++it) {
					if (*it != vi) neighbors.insert(*it);
				}
			}
```

Note for the implementer: the codebase already uses the const face-vertex circulator `mesh->cfv_ccwbegin(...)` / `TriMesh::ConstFaceVertexCCWIter`. The analogous const vertex-face circulator is `mesh->cvf_iter(vi)` / `TriMesh::ConstVertexFaceIter`. If those exact names do not compile against this OpenMesh version, use the equivalent const vertex→face circulator that does (the algorithm is: iterate vi's incident faces, skip faces not in `faceSet`, add each kept face's other two vertices). Do not fall back to scanning all of `faceSet`.

- [ ] **Step 2: Replace the linear set lookup**

In the same function, find (~line 295, inside the `for (VertexHandle vj : neighbors)` loop):

```cpp
				if (std::find(interiorVerts.begin(), interiorVerts.end(), vj) != interiorVerts.end())
```

Replace with:

```cpp
				if (interiorVerts.count(vj) > 0)
```

(`interiorVerts` is a `std::set<VertexHandle>`, so `count` is the natural O(log N) membership test. Same result.)

- [ ] **Step 3: Build**

Run the build command.
Expected: `Build succeeded.`, `0 Error(s)`. If a circulator name fails to compile, adjust per the Step 1 note and rebuild.

- [ ] **Step 4: Commit**

```powershell
git add src/Component/UVMapper.cpp
git commit -m "perf: O(N) neighbor search in UVMapper::SolveInterior"
```

---

## Task 2: Manual verification (human, running the app)

**Files:** none (runtime verification)

A build-only agent cannot do this — it requires running the GUI. Build the Release x64 exe and run it.

- [ ] **Step 1: Performance**

Select a large connected region (MultiSelect a big patch), press **+ New Texture**. The previous multi-second freeze should be gone / greatly reduced. Switching the parameterization weight (MeanValue / Uniform / Cotangent) should also respond quickly.

- [ ] **Step 2: Correctness — fresh parameterization, all weights**

With a region selected and a texture loaded, view the UV wireframe over the texture. Cycle the weight radio buttons (MeanValue, Uniform, Cotangent). For each, the UV layout should look the same as it did before this change (no garbled, collapsed, or visibly different unwrap). The texture should map onto the mesh as before.

- [ ] **Step 3: Correctness — re-edit path (`ResolveInterior`)**

Confirm a layer, then re-edit it from the Layers tab (this path also calls `SolveInterior` via `ResolveInterior`). Drag a boundary vertex; the interior should re-solve and look identical in behavior to before.

- [ ] **Step 4: Backward sanity**

Load a previously saved patch (`res/patches/back_patch_test`) and re-edit it; the unwrap should be consistent with prior behavior.

> Acceptance: UVs visually identical to pre-change behavior across all three weights and both the new-texture and re-edit paths, and the large-selection freeze is gone. (The spec's numeric bound is < 1e-5 per-vertex; in practice the neighbor set is provably identical, so any difference is ULP-scale.)

---

## Self-Review (completed during authoring)

- **Spec coverage:** Change 1 neighbor search (Task 1 Step 1), Change 2 set lookup (Task 1 Step 2), result-consistency reasoning (Task 1 "Why this preserves results"), performance + correctness across weights + re-edit path verification (Task 2). All spec sections map to a task. ✅
- **Scope:** only `SolveInterior` internals; no solver swap, no threading, no weight-formula change, no signature/caller change — matches spec Out-of-Scope. ✅
- **Placeholders:** none — exact before/after code for both edits. ✅
- **Consistency:** uses existing types (`VertexHandle`, `TriMesh::ConstFaceVertexCCWIter`) and the existing `faceSet` (`std::unordered_set<int>`, so `.count(idx)` is valid) and `interiorVerts` (`std::set<VertexHandle>`, so `.count(vj)` is valid). ✅

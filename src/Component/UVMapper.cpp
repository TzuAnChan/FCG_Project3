#include "UVMapper.h"

#include <algorithm>
#include <set>

#include <Component/TriMesh.h>
#include <Eigen/Sparse>
#include <Eigen/SParseLU>

namespace CG {
	UVMapper::Result UVMapper::Compute(const TriMesh* mesh, const std::unordered_set<int>& faceSet, Weight weight)
	{
		std::unordered_map<int, glm::vec2> uvBoundary;
		std::unordered_map<int, glm::vec2> uvInterior;
		std::unordered_map<int, glm::vec2> uvOut;
		bool isValid = false;
		
		std::vector<VertexHandle> boundary = FindBoundary(mesh, faceSet);
		if (boundary.empty()) return {};

		MapBoundaryToCircle(mesh, boundary, uvBoundary);

		isValid = SolveInterior(mesh, faceSet, uvBoundary, weight, uvInterior);

		uvOut.insert(uvBoundary.begin(), uvBoundary.end());
		uvOut.insert(uvInterior.begin(), uvInterior.end());

		return {uvOut, isValid};
	}
	std::vector<VertexHandle> UVMapper::FindBoundary(const TriMesh* mesh, const std::unordered_set<int>& faceSet)
	{
		std::vector<VertexHandle> boundary;

		//collect all boundaryHalfEdges
		std::vector<std::pair<VertexHandle, VertexHandle>> boundaryHalfEdges;
		std::set<std::pair<VertexHandle, VertexHandle>> halfEdges;
		for (int face : faceSet) {
			TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(mesh->face_handle(face));
			VertexHandle vh0 = *it; ++it;
			VertexHandle vh1 = *it; ++it;
			VertexHandle vh2 = *it;

			halfEdges.insert({ (vh0), vh1 });
			halfEdges.insert({ (vh1), vh2 });
			halfEdges.insert({ (vh2), vh0 });
		}

		for (auto pair : halfEdges) {
			if (halfEdges.find({ pair.second, pair.first }) == halfEdges.end()) {
				boundaryHalfEdges.push_back(pair);
			}
		}
		if (boundaryHalfEdges.empty()) return {};

		std::pair<VertexHandle, VertexHandle> h0 = boundaryHalfEdges[0];
		std::pair<VertexHandle, VertexHandle> h = h0;
		auto maxIter = boundaryHalfEdges.size();
		size_t iter = 0;

		while (true) {
			std::pair<VertexHandle, VertexHandle> nextH = {VertexHandle(), VertexHandle()};
			for (auto& be : boundaryHalfEdges) {
				if (be.first == h.second) {
					nextH = be;
					break;
				}
			}

			if (!nextH.first.is_valid()) return {};

			boundary.push_back(h.first);
			if (nextH == h0) break;
			if (++iter > maxIter) return {}; // safety: not a single loop
			h = nextH;
		}

		if (boundary.size() != boundaryHalfEdges.size()) {
			return {}; // multiple loops detected
		}

		return boundary;
	}
	void UVMapper::MapBoundaryToCircle(const TriMesh* mesh,
		const std::vector<VertexHandle>& boundary,
		std::unordered_map<int, glm::vec2>& uvOut)
	{
		std::vector<float> cumLen(boundary.size(), 0.0f);
		for (int i = 1; i < (int)boundary.size(); ++i) {
			glm::vec3 a = ToGlm(mesh->point(boundary[i - 1]));
			glm::vec3 b = ToGlm(mesh->point(boundary[i]));
			cumLen[i] = cumLen[i - 1] + glm::length(b - a);
		}
		// Total = last cumLen entry + closing edge (boundary.back() ¡÷ boundary[0])
		float lastEdge = glm::length(ToGlm(mesh->point(boundary.back()))
			- ToGlm(mesh->point(boundary[0])));
		float total = cumLen.back() + lastEdge;

		// Map to circle
		for (int i = 0; i < (int)boundary.size(); ++i) {
			float angle = 2.0f * glm::pi<float>() * cumLen[i] / total;
			uvOut[boundary[i].idx()] = glm::vec2(0.5f + 0.5f * cos(angle),
				0.5f + 0.5f * sin(angle));
		}
	}
	bool UVMapper::SolveInterior(const TriMesh* mesh,
		const std::unordered_set<int>& faceSet,
		const std::unordered_map<int, glm::vec2>& boundaryUVs,
		Weight weight, std::unordered_map<int, glm::vec2>& uvOut)
	{
		std::unordered_map<int, glm::vec2> boundaryUVsCopied = boundaryUVs;

		//Collect interior vertices
		std::set<VertexHandle> interiorVerts;
		for (auto face : faceSet) {
			TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(mesh->face_handle(face));
			for (int i = 0; i < 3; i++) {
				bool isInterior = true;
				VertexHandle vh = *it;
				if (boundaryUVs.count(vh.idx()) == 0) {
					interiorVerts.insert(vh);
				}
				it++;
			}
		}

		//vertToRow
		std::map<int, int> m;
		int N = interiorVerts.size();
		int idx = 0;
		for (auto vi: interiorVerts) {
			m[vi.idx()] = idx++;
		}

		//Build Eigen
		Eigen::SparseMatrix<double> A(N, N);
		Eigen::VectorXd bu(N), bv(N);
		bu.setZero();
		bv.setZero();

		for (auto pair : m) {
			std::unordered_set<VertexHandle> neighbors;
			for (auto face : faceSet) {
				TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(mesh->face_handle(face));
				std::vector<VertexHandle> vhs = { *it++, *it++, *it };

				bool isTargetFace = false;
				for (auto vh : vhs) {
					if (vh == mesh->vertex_handle(pair.first)) {
						isTargetFace = true;
						break;
					}
				}

				if (isTargetFace) {
					for (auto vh : vhs) {
						if (vh != mesh->vertex_handle(pair.first)) {
							neighbors.insert(vh);
						}
					}
				}
			}

			int degree = neighbors.size();
			int r = pair.second;
			A.insert(r, r) = 1.0;
			
			for (VertexHandle vj : neighbors) {
				double w = 1.0 / degree;
				if (std::find(interiorVerts.begin(), interiorVerts.end(), vj) != interiorVerts.end())
					A.insert(r, m[vj.idx()]) -= w;
				else {
					bu(r) += w * boundaryUVsCopied[vj.idx()].x;
					bv(r) += w * boundaryUVsCopied[vj.idx()].y;
				}

			}
		}

		Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
		solver.compute(A);
		if (solver.info() != Eigen::Success) return false;
		Eigen::VectorXd u = solver.solve(bu);
		Eigen::VectorXd v = solver.solve(bv);

		for (auto pair : m) {
			uvOut[pair.first] = glm::vec2((float)u(pair.second), (float)v(pair.second));
		}

		return true;
	}
}

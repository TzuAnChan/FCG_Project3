#include "UVMapper.h"

#include <algorithm>
#include <set>
#include <chrono>
#include <iostream>

#include <Component/TriMesh.h>
#include <Eigen/Sparse>
#include <Eigen/SParseLU>

// Temporary diagnostic timer helper (evaluation branch)
namespace { using DiagClock = std::chrono::high_resolution_clock;
	static double DiagMs(DiagClock::time_point a, DiagClock::time_point b) {
		return std::chrono::duration<double, std::milli>(b - a).count();
	}
}

namespace CG {
	UVMapper::Result UVMapper::Compute(const TriMesh* mesh, const std::unordered_set<int>& faceSet, Weight weight)
	{
		std::unordered_map<int, glm::vec2> uvBoundary;
		std::unordered_map<int, glm::vec2> uvInterior;
		std::unordered_map<int, glm::vec2> uvOut;
		bool isValid = false;

		auto _c0 = DiagClock::now();
		std::vector<VertexHandle> boundary = FindBoundary(mesh, faceSet);
		auto _c1 = DiagClock::now();
		if (boundary.empty()) return {};

		MapBoundaryToCircle(mesh, boundary, uvBoundary);
		auto _c2 = DiagClock::now();

		isValid = SolveInterior(mesh, faceSet, uvBoundary, weight, uvInterior);
		auto _c3 = DiagClock::now();
		std::cout << "[Compute] faces=" << faceSet.size() << " boundary=" << boundary.size()
		          << " | FindBoundary=" << DiagMs(_c0, _c1) << "ms"
		          << " MapBoundary=" << DiagMs(_c1, _c2) << "ms"
		          << " SolveInterior=" << DiagMs(_c2, _c3) << "ms" << std::endl;

		uvOut.insert(uvBoundary.begin(), uvBoundary.end());
		uvOut.insert(uvInterior.begin(), uvInterior.end());

		Result res;
		res.uvs   = uvOut;
		res.valid = isValid;
		for (int i = 0; i < (int)boundary.size(); i++)
			res.boundaryVerts.insert(boundary[i].idx());
		return res;
	}

	UVMapper::Result UVMapper::ResolveInterior(const TriMesh* mesh,
		const std::unordered_set<int>& faceSet,
		const std::unordered_map<int, glm::vec2>& currentUVs,
		Weight weight)
	{
		std::vector<VertexHandle> boundary = FindBoundary(mesh, faceSet);
		if (boundary.empty()) return Compute(mesh, faceSet, weight);

		std::unordered_map<int, glm::vec2> boundaryUVs;
		for (int i = 0; i < (int)boundary.size(); i++) {
			auto it = currentUVs.find(boundary[i].idx());
			if (it == currentUVs.end())
				return Compute(mesh, faceSet, weight); // fallback: missing boundary UV
			boundaryUVs[boundary[i].idx()] = it->second;
		}

		std::unordered_map<int, glm::vec2> interiorUVs;
		bool valid = SolveInterior(mesh, faceSet, boundaryUVs, weight, interiorUVs);

		Result res;
		res.uvs.insert(boundaryUVs.begin(), boundaryUVs.end());
		res.uvs.insert(interiorUVs.begin(), interiorUVs.end());
		res.valid = valid;
		for (int i = 0; i < (int)boundary.size(); i++)
			res.boundaryVerts.insert(boundary[i].idx());
		return res;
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
		// Total = last cumLen entry + closing edge (boundary.back() �� boundary[0])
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
		auto _sBuild0 = DiagClock::now();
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
		if (N == 0) return true;  // �S���������I�A������^�]boundary UV �N���F�^
		int idx = 0;
		for (auto vi: interiorVerts) {
			m[vi.idx()] = idx++;
		}

		//Build Eigen
		Eigen::SparseMatrix<double> A(N, N);
		std::vector<Eigen::Triplet<double>> triplets;
		triplets.reserve(N * 7);   // ~1 diagonal + average interior-neighbor count per row
		Eigen::VectorXd bu(N), bv(N);
		bu.setZero();
		bv.setZero();

		for (auto pair : m) {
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
			
			std::vector<double> wRaw;
			double wSum = 0.0;
			switch (weight) {
			case Weight::Uniform :
				wRaw = std::vector<double>(neighbors.size(), 1.0);
				wSum = neighbors.size();
				break;
			case Weight::Cotangent:
				for (VertexHandle vj : neighbors) {
					double wTemp = 0.0;
					// find both opposite points of edge (vi, vj)
					//first part
					HalfedgeHandle hh = mesh->find_halfedge(vi, vj);
					if (!hh.is_valid() || !mesh->face_handle(hh).is_valid())
					{
						// skip this face, do nothing
					}
					else {
						HalfedgeHandle nextHH = mesh->next_halfedge_handle(hh);
						VertexHandle vk = mesh->to_vertex_handle(nextHH);
						glm::vec3 vectorJK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vj));
						glm::vec3 vectorIK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
						wTemp += glm::dot(vectorJK, vectorIK) / glm::length(glm::cross(vectorJK, vectorIK));
					}
					
					//the other
					hh = mesh->find_halfedge(vj, vi);
					if (!hh.is_valid() || !mesh->face_handle(hh).is_valid())
					{
						// skip this face, do nothing
					}
					else {

						HalfedgeHandle nextHH = mesh->next_halfedge_handle(hh);
						VertexHandle vk = mesh->to_vertex_handle(nextHH);
						glm::vec3 vectorJK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vj));
						glm::vec3 vectorIK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
						wTemp += glm::dot(vectorJK, vectorIK) / glm::length(glm::cross(vectorJK, vectorIK));
					}

					//save W
					wTemp = glm::clamp<double>(wTemp, -10.0, 10.0);
					wRaw.push_back(wTemp);
					wSum += wTemp;
				}
				break;
			case Weight::MeanValue:
				for (VertexHandle vj : neighbors) {
					double wTemp = 0.0;
					// find both angle at vi betwenn the two faces where edge(vi, vj) sit
					//first part
					HalfedgeHandle hh = mesh->find_halfedge(vi, vj);
					if (!hh.is_valid() || !mesh->face_handle(hh).is_valid())
					{
						// skip this face, do nothing
					}
					else {
						HalfedgeHandle nextHH = mesh->next_halfedge_handle(hh);
						VertexHandle vk = mesh->to_vertex_handle(nextHH);
						glm::vec3 toJ = ToGlm(mesh->point(vj)) - ToGlm(mesh->point(vi));
						glm::vec3 toK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
						double angleVI = glm::acos((double)glm::clamp(glm::dot(glm::normalize(toJ), glm::normalize(toK)), -1.0f, 1.0f));
						wTemp += glm::tan(angleVI / 2.0);
					}
					//the other
					hh = mesh->find_halfedge(vj, vi);
					if (!hh.is_valid() || !mesh->face_handle(hh).is_valid())
					{
						// skip this face, do nothing
					}
					else
					{
						HalfedgeHandle nextHH = mesh->next_halfedge_handle(hh);
						VertexHandle vk = mesh->to_vertex_handle(nextHH);
						glm::vec3 toJ = ToGlm(mesh->point(vj)) - ToGlm(mesh->point(vi));
						glm::vec3 toK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
						double angleVI = glm::acos((double)glm::clamp(glm::dot(glm::normalize(toJ), glm::normalize(toK)), -1.0f, 1.0f));
						wTemp += glm::tan(angleVI / 2.0);
					}
					//save W
					wTemp /= glm::length(ToGlm(mesh->point(vi)) - ToGlm(mesh->point(vj)));
					wRaw.push_back(wTemp);
					wSum += wTemp;
				}
				break;
			}

			if (wSum < 1e-8) return false;

			int r = pair.second;
			triplets.emplace_back(r, r, 1.0);
			int idx = 0;

			for (VertexHandle vj : neighbors) {

				double w = wRaw[idx] / wSum;
				if (interiorVerts.count(vj) > 0)
					triplets.emplace_back(r, m[vj.idx()], -w);
				else {
					bu(r) += w * boundaryUVsCopied[vj.idx()].x;
					bv(r) += w * boundaryUVsCopied[vj.idx()].y;
				}
				idx++;
			}
		}

		A.setFromTriplets(triplets.begin(), triplets.end());
		auto _s1 = DiagClock::now();

		Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
		solver.compute(A);
		if (solver.info() != Eigen::Success) return false;
		auto _s2 = DiagClock::now();
		Eigen::VectorXd u = solver.solve(bu);
		Eigen::VectorXd v = solver.solve(bv);
		auto _s3 = DiagClock::now();
		std::cout << "  [SolveInterior] N=" << N
		          << " | build=" << DiagMs(_sBuild0, _s1) << "ms"
		          << " LU=" << DiagMs(_s1, _s2) << "ms"
		          << " solve=" << DiagMs(_s2, _s3) << "ms" << std::endl;

		for (auto pair : m) {
			uvOut[pair.first] = glm::vec2((float)u(pair.second), (float)v(pair.second));
		}

		return true;
	}
}

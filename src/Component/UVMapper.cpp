#include "UVMapper.h"

#include <algorithm>
#include <set>
#include <Component/TriMesh.h>

namespace CG {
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
}

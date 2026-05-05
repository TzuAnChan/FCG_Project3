#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <Component/TriMesh.h>

namespace CG {
    class UVMapper {
    public:
        enum class Weight { Uniform, Cotangent, MeanValue };

        struct Result {
            std::unordered_map<int, glm::vec2> uvs;  // vertex idx ¡÷ (u,v)
            bool valid = false;
        };

        Result Compute(const TriMesh* mesh,
            const std::unordered_set<int>& faceSet,
            Weight weight);

    private:
        // Returns ordered boundary vertex handles (CCW), or empty if not single loop
        std::vector<VertexHandle> FindBoundary(const TriMesh* mesh,
            const std::unordered_set<int>& faceSet);

        void MapBoundaryToCircle(const TriMesh* mesh,
            const std::vector<VertexHandle>& boundary,
            std::unordered_map<int, glm::vec2>& uvOut);

        bool SolveInterior(const TriMesh* mesh,
            const std::unordered_set<int>& faceSet,
            const std::unordered_map<int, glm::vec2>& boundaryUVs,
            Weight weight,
            std::unordered_map<int, glm::vec2>& uvOut);

        float CotWeight(const TriMesh* mesh, VertexHandle vi, VertexHandle vj,
            const std::unordered_set<int>& faceSet);
        float MeanValueWeight(const TriMesh* mesh, VertexHandle vi, VertexHandle vj,
            const std::unordered_set<int>& faceSet);

        glm::vec3 ToGlm(const TriMesh::Point& p) {
            return glm::vec3((float)p[0], (float)p[1], (float)p[2]);
        }
    };
}
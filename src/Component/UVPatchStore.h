#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <string>

namespace CG {
    class UVPatchStore {
    public:
        void MergePatch(const std::unordered_map<int, glm::vec2>& patch);
        const std::unordered_map<int, glm::vec2>& GetAllUVs() const { return uvMap; }
        bool SavePatch(const std::unordered_map<int, glm::vec2>& patch,
                       const std::string& path);
        bool LoadAndMerge(const std::string& path);
        void Clear();

    private:
        std::unordered_map<int, glm::vec2> uvMap;
    };
}

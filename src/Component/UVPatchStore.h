#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

namespace CG {
    class UVPatchStore {
    public:
        struct LayerData {
            std::unordered_map<int, glm::vec2> uvs;
            std::string texturePath;
            std::unordered_set<int> faceSet;   // faces selected when UV was computed
        };

        bool SaveLayers(const std::vector<LayerData>& layers, const std::string& path);
        std::vector<LayerData> LoadLayers(const std::string& path);
    };
}

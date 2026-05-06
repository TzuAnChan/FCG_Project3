#pragma once
#include <glm/glm.hpp>
#include <unordered_map>
#include <string>
#include <vector>

namespace CG {
    class UVPatchStore {
    public:
        struct LayerData {
            std::unordered_map<int, glm::vec2> uvs;
            std::string texturePath;
        };

        bool SaveLayers(const std::vector<LayerData>& layers, const std::string& path);
        std::vector<LayerData> LoadLayers(const std::string& path);
    };
}

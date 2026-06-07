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
            std::unordered_map<int, glm::vec2> uvs;      // final (post-transform) UVs for rendering
            std::unordered_map<int, glm::vec2> baseUVs;  // pre-transform snapshot (empty = legacy layer)
            std::string texturePath;
            std::unordered_set<int> faceSet;
            float     uvRotationDeg = 0.0f;
            glm::vec2 uvTranslation = {0.0f, 0.0f};
            float     uvScale       = 1.0f;
            glm::vec2 uvRepeat      = {1.0f, 1.0f};
            bool      uvFlipH       = false;
            bool      uvFlipV       = false;
            float     opacity       = 1.0f;
            bool      tintEnabled   = false;
            glm::vec3 baseColor     = {1.0f, 1.0f, 1.0f};
        };

        bool SaveLayers(const std::vector<LayerData>& layers, const std::string& path);
        std::vector<LayerData> LoadLayers(const std::string& path);
    };
}

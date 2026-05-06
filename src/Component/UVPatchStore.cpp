#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>

using json = nlohmann::json;

namespace CG {

    bool UVPatchStore::SaveLayers(const std::vector<LayerData>& layers, const std::string& path) {
        json j;
        json arr = json::array();
        for (auto& layer : layers) {
            json patch = json::array();
            for (auto& kv : layer.uvs)
                patch.push_back({{"vertex_idx", kv.first}, {"u", kv.second.x}, {"v", kv.second.y}});
            arr.push_back({{"texture_path", layer.texturePath}, {"patch", patch}});
        }
        j["layers"] = arr;
        std::ofstream f(path);
        if (!f) return false;
        f << j.dump(2);
        return true;
    }

    std::vector<UVPatchStore::LayerData> UVPatchStore::LoadLayers(const std::string& path) {
        std::vector<LayerData> result;
        std::ifstream f(path);
        if (!f) return result;
        json j;
        try { f >> j; } catch (...) { return result; }

        // New multi-layer format
        if (j.contains("layers")) {
            for (auto& layerJson : j["layers"]) {
                LayerData layer;
                layer.texturePath = layerJson.value("texture_path", "");
                for (auto& elem : layerJson["patch"]) {
                    int idx = elem["vertex_idx"].get<int>();
                    layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
                }
                result.push_back(std::move(layer));
            }
        }
        // Legacy single-layer format
        else if (j.contains("patch")) {
            LayerData layer;
            layer.texturePath = j.value("texture_path", "");
            for (auto& elem : j["patch"]) {
                int idx = elem["vertex_idx"].get<int>();
                layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
            }
            result.push_back(std::move(layer));
        }
        return result;
    }

}

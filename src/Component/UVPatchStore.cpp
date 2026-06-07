#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>

using json = nlohmann::json;

namespace CG {

    bool UVPatchStore::SaveLayers(const std::vector<LayerData>& layers, const std::string& path) {
        json j;
        json arr = json::array();
        for (const auto& layer : layers) {
            json patch = json::array();
            for (const auto& kv : layer.uvs)
                patch.push_back({{"vertex_idx", kv.first}, {"u", kv.second.x}, {"v", kv.second.y}});
            json faceArr = json::array();
            for (int fi : layer.faceSet)
                faceArr.push_back(fi);
            json obj = {
                {"texture_path", layer.texturePath},
                {"face_set", faceArr},
                {"patch", patch}
            };
            if (layer.opacity != 1.0f)
                obj["opacity"] = layer.opacity;
            if (layer.tintEnabled)
                obj["tint_enabled"] = layer.tintEnabled;
            if (layer.baseColor != glm::vec3(1.0f))
                obj["base_color"] = { layer.baseColor.x, layer.baseColor.y, layer.baseColor.z };
            // repeat_u and repeat_v are written/omitted as a pair so the loader's 1.0 default stays consistent
            if (layer.uvRepeat.x != 1.0f || layer.uvRepeat.y != 1.0f) {
                obj["repeat_u"] = layer.uvRepeat.x;
                obj["repeat_v"] = layer.uvRepeat.y;
            }
            arr.push_back(obj);
        }
        j["layers"] = arr;
        std::ofstream f(path);
        if (!f) return false;
        f << j.dump(2);
        if (!f) return false;
        return true;
    }

    std::vector<UVPatchStore::LayerData> UVPatchStore::LoadLayers(const std::string& path) {
        std::vector<LayerData> result;
        std::ifstream f(path);
        if (!f) return result;
        json j;
        try { f >> j; } catch (...) { return result; }

        if (j.contains("layers")) {
            for (const auto& layerJson : j["layers"]) {
                LayerData layer;
                layer.texturePath = layerJson.value("texture_path", "");
                layer.opacity = layerJson.value("opacity", 1.0f);
                layer.tintEnabled = layerJson.value("tint_enabled", false);
                if (layerJson.contains("base_color") && layerJson["base_color"].is_array()
                    && layerJson["base_color"].size() == 3) {
                    const auto& bc = layerJson["base_color"];
                    layer.baseColor = glm::vec3(bc[0].get<float>(), bc[1].get<float>(), bc[2].get<float>());
                }
                layer.uvRepeat = glm::vec2(layerJson.value("repeat_u", 1.0f),
                                           layerJson.value("repeat_v", 1.0f));
                if (layerJson.contains("face_set")) {
                    for (const auto& fi : layerJson["face_set"])
                        layer.faceSet.insert(fi.get<int>());
                }
                for (const auto& elem : layerJson["patch"]) {
                    int idx = elem["vertex_idx"].get<int>();
                    layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
                }
                result.push_back(std::move(layer));
            }
        }
        else if (j.contains("patch")) {
            LayerData layer;
            layer.texturePath = j.value("texture_path", "");
            layer.opacity = j.value("opacity", 1.0f);
            layer.uvRepeat = glm::vec2(j.value("repeat_u", 1.0f),
                                       j.value("repeat_v", 1.0f));
            for (const auto& elem : j["patch"]) {
                int idx = elem["vertex_idx"].get<int>();
                layer.uvs[idx] = glm::vec2(elem["u"].get<float>(), elem["v"].get<float>());
            }
            result.push_back(std::move(layer));
        }
        return result;
    }

}

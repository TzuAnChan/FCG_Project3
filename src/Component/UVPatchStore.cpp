#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>
#include <algorithm>
#include <iterator>
#include <iostream>
#include <sys/stat.h>
#include <direct.h>

using json = nlohmann::json;

// C++14-safe file helpers (project builds as C++14, so no <filesystem>).
namespace {
    bool PathExists(const std::string& p) {
        struct _stat st;
        return _stat(p.c_str(), &st) == 0;
    }
    long long FileSizeBytes(const std::string& p) {
        struct _stat st;
        return (_stat(p.c_str(), &st) == 0) ? (long long)st.st_size : -1;
    }
    // Byte-for-byte content comparison (size first, then contents).
    bool FilesEqual(const std::string& a, const std::string& b) {
        long long sa = FileSizeBytes(a), sb = FileSizeBytes(b);
        if (sa < 0 || sb < 0 || sa != sb) return false;
        std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
        if (!fa || !fb) return false;
        return std::equal(std::istreambuf_iterator<char>(fa), std::istreambuf_iterator<char>(),
                          std::istreambuf_iterator<char>(fb));
    }
    bool CopyFileBytes(const std::string& src, const std::string& dst) {
        std::ifstream in(src, std::ios::binary);
        if (!in) return false;
        std::ofstream out(dst, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << in.rdbuf();
        return !out.fail();
    }
    std::string FileNameOf(const std::string& p) {
        size_t s = p.find_last_of("/\\");
        return (s == std::string::npos) ? p : p.substr(s + 1);
    }

    // Copy a texture into res/textures/ and return the relative path to store in
    // the patch ("res/textures/<name>"). Collisions are resolved by content:
    //   - identical content already bundled -> reuse that name (no copy)
    //   - same name, different content       -> console warning + append _1, _2, ...
    // Empty input -> "".
    std::string BundleTextureToRes(const std::string& srcPath) {
        if (srcPath.empty()) return "";
        _mkdir("res");
        _mkdir("res/textures");   // -1 if it already exists; ignored

        std::string filename = FileNameOf(srcPath);
        std::string dest = "res/textures/" + filename;

        if (PathExists(dest)) {
            if (FilesEqual(srcPath, dest))
                return dest;   // identical content already bundled

            // Collision: same filename, different content. Find a free/identical suffix.
            size_t dot = filename.find_last_of('.');
            std::string stem = (dot == std::string::npos) ? filename : filename.substr(0, dot);
            std::string ext  = (dot == std::string::npos) ? ""       : filename.substr(dot);
            for (int n = 1; ; ++n) {
                std::string cand = "res/textures/" + stem + "_" + std::to_string(n) + ext;
                if (FilesEqual(srcPath, cand)) return cand;
                if (!PathExists(cand)) { dest = cand; break; }
            }
            std::cerr << "[SaveLayers] texture name collision on '" << filename
                      << "'; saving as '" << FileNameOf(dest) << "'\n";
        }

        if (!CopyFileBytes(srcPath, dest))
            std::cerr << "[SaveLayers] could not copy texture '" << srcPath
                      << "' into res/textures; writing relative path anyway\n";

        return dest;
    }
}

namespace CG {

    bool UVPatchStore::SaveLayers(const std::vector<LayerData>& layers, const std::string& path) {
        json j;
        json arr = json::array();
        for (const auto& layer : layers) {
            std::string relTexPath = BundleTextureToRes(layer.texturePath);
            json patch = json::array();
            for (const auto& kv : layer.uvs)
                patch.push_back({{"vertex_idx", kv.first}, {"u", kv.second.x}, {"v", kv.second.y}});
            json faceArr = json::array();
            for (int fi : layer.faceSet)
                faceArr.push_back(fi);
            json obj = {
                {"texture_path", relTexPath},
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

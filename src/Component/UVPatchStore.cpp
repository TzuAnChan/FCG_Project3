#include <Component/UVPatchStore.h>
#include <json.hpp>
#include <fstream>

using json = nlohmann::json;

namespace CG {

    void UVPatchStore::MergePatch(const std::unordered_map<int, glm::vec2>& patch) {
        for (auto it = patch.begin(); it != patch.end(); ++it)
            uvMap[it->first] = it->second;
    }

    void UVPatchStore::Clear() {
        uvMap.clear();
    }

    bool UVPatchStore::SavePatch(const std::unordered_map<int, glm::vec2>& patch,
                                  const std::string& path) {
        json j;
        json arr = json::array();
        for (auto it = patch.begin(); it != patch.end(); ++it)
            arr.push_back({{"vertex_idx", it->first}, {"u", it->second.x}, {"v", it->second.y}});
        j["patch"] = arr;
        std::ofstream f(path);
        if (!f) return false;
        f << j.dump(2);
        return true;
    }

    bool UVPatchStore::LoadAndMerge(const std::string& path) {
        std::ifstream f(path);
        if (!f) return false;
        json j;
        try {
            f >> j;
        } catch (...) {
            return false;
        }
        std::unordered_map<int, glm::vec2> loaded;
        for (auto& elem : j["patch"]) {
            int idx = elem["vertex_idx"].get<int>();
            float u = elem["u"].get<float>();
            float v = elem["v"].get<float>();
            loaded[idx] = glm::vec2(u, v);
        }
        MergePatch(loaded);
        return true;
    }

}

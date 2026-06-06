#pragma once
#include <Component/TriMesh.h>
#include <vector>
#include <utility>
#include <unordered_set>

namespace CG {
// EdgeRingTool: 由使用者挑選 2 個以上的種子頂點，
// 計算通過所有種子的最短封閉邊環 (cycle)，
// 再以該環為界把網格切成兩半 (faceset)，並對外提供其中一半。
// 本類別只負責純邏輯與狀態，不含任何 OpenGL / ImGui / 輸入處理。
class EdgeRingTool {
public:
    enum class State { Idle, PickingSeeds, RingComputed };

    void Activate();      // Idle -> PickingSeeds, 清除先前資料
    void Deactivate();    // -> Idle

    void AddSeedVertex(int vertIdx);   // 只在 PickingSeeds 有意義；附加（忽略完全重複者）

    // 執行演算法；若種子數 < 2 或洪水填充未產生剛好 2 個連通元件則回傳 false。
    // 成功時：狀態 -> RingComputed 並填入 ring / side 資料。
    bool ComputeRing(const TriMesh& mesh);

    void ToggleSide();    // 在 0 與 1 間切換 activeSide（只在 RingComputed 有意義）
    void Clear();         // 重置所有資料，狀態 -> Idle

    State GetState() const;
    const std::vector<int>&                GetSeedVertices()  const;
    const std::vector<std::pair<int, int>>& GetRingEdges()    const;  // 排序後的邊 (頂點 idx)，供渲染
    const std::unordered_set<int>&         GetActiveFaceSet() const;  // activeSide==0 回傳 sideA，否則 sideB

private:
    State state = State::Idle;
    std::vector<int> seedVertices;
    std::vector<std::pair<int, int>> ringEdges;   // 排序後的邊 (頂點 idx)，供渲染
    std::vector<int> ringVertices;                // 排序後的環頂點序列（輔助用）
    std::unordered_set<int> sideA, sideB;
    int activeSide = 0;                            // 0 = sideA, 1 = sideB
};
}

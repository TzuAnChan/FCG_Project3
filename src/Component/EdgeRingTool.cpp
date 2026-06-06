#include "EdgeRingTool.h"

#include <queue>
#include <limits>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace CG {

namespace {
    // 將一條無向邊正規化為 (min, max)，作為 cut set / 鄰接判斷的 key。
    inline long long EdgeKey(int a, int b) {
        if (a > b) std::swap(a, b);
        return (static_cast<long long>(a) << 32) | static_cast<unsigned int>(b);
    }

    // 對單一來源頂點在網格頂點圖上跑 Dijkstra。
    // 輸出：dist[v]、pred[v]（前驅頂點 idx，來源為 -1）。
    void Dijkstra(const TriMesh& mesh, int src,
                  std::vector<double>& dist, std::vector<int>& pred) {
        const int n = static_cast<int>(mesh.n_vertices());
        dist.assign(n, std::numeric_limits<double>::infinity());
        pred.assign(n, -1);
        dist[src] = 0.0;

        using PQItem = std::pair<double, int>;  // (距離, 頂點 idx)
        std::priority_queue<PQItem, std::vector<PQItem>, std::greater<PQItem>> pq;
        pq.push({ 0.0, src });

        while (!pq.empty()) {
            PQItem top = pq.top();
            pq.pop();
            double d = top.first;
            int u = top.second;
            if (d > dist[u]) continue;  // 過期項目

            VertexHandle uh = mesh.vertex_handle(u);
            Point pu = mesh.point(uh);
            for (auto vv = mesh.cvv_iter(uh); vv.is_valid(); ++vv) {
                int v = vv->idx();
                double w = (mesh.point(*vv) - pu).norm();
                double nd = d + w;
                if (nd < dist[v]) {
                    dist[v] = nd;
                    pred[v] = u;
                    pq.push({ nd, v });
                }
            }
        }
    }

    // 由 pred 陣列重建 src -> dst 的頂點路徑（含端點），順序為 src 在前。
    std::vector<int> ReconstructPath(const std::vector<int>& pred, int src, int dst) {
        std::vector<int> path;
        if (pred[dst] == -1 && dst != src) return path;  // 不可達
        int cur = dst;
        while (cur != -1) {
            path.push_back(cur);
            if (cur == src) break;
            cur = pred[cur];
        }
        std::reverse(path.begin(), path.end());
        return path;
    }

    // 步驟 2a：Held-Karp 精確最短 Hamiltonian cycle（N <= 12）。
    // 固定 start = 0，回傳拜訪所有種子並回到 start 的種子順序。
    std::vector<int> HeldKarp(const std::vector<std::vector<double>>& dist, int n) {
        const int FULL = 1 << n;
        const double INF = std::numeric_limits<double>::infinity();
        // dp[mask][j] = 從 0 出發，拜訪 mask 中的點，目前停在 j 的最小成本。
        std::vector<std::vector<double>> dp(FULL, std::vector<double>(n, INF));
        std::vector<std::vector<int>> par(FULL, std::vector<int>(n, -1));
        dp[1][0] = 0.0;  // 只拜訪了 0，停在 0

        for (int mask = 1; mask < FULL; ++mask) {
            if (!(mask & 1)) continue;  // 必須包含起點 0
            for (int j = 0; j < n; ++j) {
                if (!(mask & (1 << j)) || dp[mask][j] == INF) continue;
                for (int k = 0; k < n; ++k) {
                    if (mask & (1 << k)) continue;
                    double nd = dp[mask][j] + dist[j][k];
                    int nmask = mask | (1 << k);
                    if (nd < dp[nmask][k]) {
                        dp[nmask][k] = nd;
                        par[nmask][k] = j;
                    }
                }
            }
        }

        // 收尾：回到起點 0
        double best = INF;
        int bestLast = -1;
        for (int j = 1; j < n; ++j) {
            if (dp[FULL - 1][j] == INF) continue;
            double total = dp[FULL - 1][j] + dist[j][0];
            if (total < best) {
                best = total;
                bestLast = j;
            }
        }

        std::vector<int> order;
        if (bestLast == -1) {
            // 退化情形（例如 n==1，理論上不會走到）：直接順序輸出
            for (int i = 0; i < n; ++i) order.push_back(i);
            return order;
        }

        int mask = FULL - 1;
        int cur = bestLast;
        while (cur != -1) {
            order.push_back(cur);
            int p = par[mask][cur];
            mask ^= (1 << cur);
            cur = p;
        }
        std::reverse(order.begin(), order.end());  // 變回 0 開頭
        return order;
    }

    // 步驟 2b：貪婪最近鄰（N > 12），由 0 出發。
    std::vector<int> NearestNeighbor(const std::vector<std::vector<double>>& dist, int n) {
        std::vector<int> order;
        std::vector<bool> used(n, false);
        int cur = 0;
        order.push_back(0);
        used[0] = true;
        for (int step = 1; step < n; ++step) {
            int next = -1;
            double best = std::numeric_limits<double>::infinity();
            for (int k = 0; k < n; ++k) {
                if (used[k]) continue;
                if (dist[cur][k] < best) {
                    best = dist[cur][k];
                    next = k;
                }
            }
            if (next == -1) break;
            used[next] = true;
            order.push_back(next);
            cur = next;
        }
        return order;
    }
}

void EdgeRingTool::Activate() {
    Clear();
    state = State::PickingSeeds;
}

void EdgeRingTool::Deactivate() {
    state = State::Idle;
}

void EdgeRingTool::AddSeedVertex(int vertIdx) {
    if (state != State::PickingSeeds) return;
    // 忽略完全重複（相同 idx）。
    if (std::find(seedVertices.begin(), seedVertices.end(), vertIdx) != seedVertices.end())
        return;
    seedVertices.push_back(vertIdx);
}

bool EdgeRingTool::ComputeRing(const TriMesh& mesh) {
    const int N = static_cast<int>(seedVertices.size());
    if (N < 2) return false;

    // ---- 步驟 1：所有種子間的最短路徑（每個種子跑一次 Dijkstra）----
    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 0.0));
    // path[i][j]：種子 i 到種子 j 的頂點 idx 路徑（含端點）。
    std::vector<std::vector<std::vector<int>>> path(
        N, std::vector<std::vector<int>>(N));

    for (int i = 0; i < N; ++i) {
        std::vector<double> d;
        std::vector<int> pred;
        Dijkstra(mesh, seedVertices[i], d, pred);
        for (int j = 0; j < N; ++j) {
            int srcV = seedVertices[i];
            int dstV = seedVertices[j];
            dist[i][j] = d[dstV];
            path[i][j] = ReconstructPath(pred, srcV, dstV);
        }
    }

    // ---- 步驟 2：通過種子的最短 Hamiltonian cycle ----
    std::vector<int> order = (N <= 12) ? HeldKarp(dist, N) : NearestNeighbor(dist, N);
    if (static_cast<int>(order.size()) != N) return false;  // 無法形成完整環

    // ---- 步驟 3：組合 ring（去除接合處重複頂點）----
    std::vector<int> ring;
    for (int k = 0; k < N; ++k) {
        int a = order[k];
        int b = order[(k + 1) % N];
        const std::vector<int>& seg = path[a][b];
        if (seg.empty()) return false;  // 某段不可達
        // 串接：跳過每段的第一個頂點，避免與前一段尾端重複。
        for (size_t s = (ring.empty() ? 0 : 1); s < seg.size(); ++s) {
            ring.push_back(seg[s]);
        }
    }
    // 環為封閉迴圈：尾端應等於起點，移除重複的收尾頂點。
    if (ring.size() >= 2 && ring.front() == ring.back()) {
        ring.pop_back();
    }
    // 移除任何連續重複（保險）。
    std::vector<int> cleanRing;
    for (int v : ring) {
        if (cleanRing.empty() || cleanRing.back() != v) cleanRing.push_back(v);
    }
    if (cleanRing.size() >= 2 && cleanRing.front() == cleanRing.back()) {
        cleanRing.pop_back();
    }
    if (cleanRing.size() < 3) return false;  // 無法構成有意義的環

    // 由乾淨環頂點序列推導 ringEdges（含收尾邊）。
    std::vector<std::pair<int, int>> edges;
    const int R = static_cast<int>(cleanRing.size());
    for (int i = 0; i < R; ++i) {
        int v0 = cleanRing[i];
        int v1 = cleanRing[(i + 1) % R];
        edges.push_back({ v0, v1 });
    }

    // ---- 步驟 4：對兩側洪水填充 ----
    // 將 ring edges 視為切割邊（cut edges），以正規化 key 存入集合。
    std::unordered_set<long long> cutSet;
    for (const auto& e : edges) {
        cutSet.insert(EdgeKey(e.first, e.second));
    }

    const int nFaces = static_cast<int>(mesh.n_faces());
    std::vector<int> faceComp(nFaces, -1);  // -1 表示未標記
    int compCount = 0;

    for (auto seedFh : mesh.faces()) {
        int seedFi = seedFh.idx();
        if (faceComp[seedFi] != -1) continue;

        int comp = compCount++;
        std::queue<int> q;
        q.push(seedFi);
        faceComp[seedFi] = comp;

        while (!q.empty()) {
            int cur = q.front();
            q.pop();
            FaceHandle fh = mesh.face_handle(cur);
            for (auto fh_it = mesh.cfh_begin(fh); fh_it != mesh.cfh_end(fh); ++fh_it) {
                FaceHandle opp = mesh.face_handle(mesh.opposite_halfedge_handle(*fh_it));
                if (!opp.is_valid()) continue;
                int a = mesh.from_vertex_handle(*fh_it).idx();
                int b = mesh.to_vertex_handle(*fh_it).idx();
                // 共享邊若為切割邊則不可跨越。
                if (cutSet.count(EdgeKey(a, b))) continue;
                int oppIdx = opp.idx();
                if (faceComp[oppIdx] == -1) {
                    faceComp[oppIdx] = comp;
                    q.push(oppIdx);
                }
            }
        }
    }

    if (compCount != 2) return false;  // 必須剛好兩個連通元件

    std::unordered_set<int> newSideA, newSideB;
    for (int fi = 0; fi < nFaces; ++fi) {
        if (faceComp[fi] == 0) newSideA.insert(fi);
        else if (faceComp[fi] == 1) newSideB.insert(fi);
    }

    // ---- 成功：提交結果並更新狀態 ----
    ringVertices = std::move(cleanRing);
    ringEdges = std::move(edges);
    sideA = std::move(newSideA);
    sideB = std::move(newSideB);
    activeSide = 0;
    state = State::RingComputed;
    return true;
}

void EdgeRingTool::ToggleSide() {
    if (state != State::RingComputed) return;
    activeSide = (activeSide == 0) ? 1 : 0;
}

void EdgeRingTool::Clear() {
    state = State::Idle;
    seedVertices.clear();
    ringEdges.clear();
    ringVertices.clear();
    sideA.clear();
    sideB.clear();
    activeSide = 0;
}

EdgeRingTool::State EdgeRingTool::GetState() const {
    return state;
}

const std::vector<int>& EdgeRingTool::GetSeedVertices() const {
    return seedVertices;
}

const std::vector<std::pair<int, int>>& EdgeRingTool::GetRingEdges() const {
    return ringEdges;
}

const std::unordered_set<int>& EdgeRingTool::GetActiveFaceSet() const {
    return (activeSide == 0) ? sideA : sideB;
}

}

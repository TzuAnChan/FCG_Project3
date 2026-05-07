# Phase 2 Spec 驗收報告

**日期：** 2026-05-07  
**對照 spec：** `docs/superpowers/specs/2026-05-04-phase2-design.md`  
**評估範圍：** Quiz 8 — UV Parameterization & Texture Mapping

---

## 總結

大部分核心功能已實作且與 spec 吻合，但架構層面有數個**刻意擴展**（非缺陷）以及一個需注意的**演算法偏差**（MeanValue 角度計算）。

---

## 已符合 spec 的項目

| 功能 | 狀態 | 說明 |
|------|------|------|
| 新增檔案 `UVMapper.h/.cpp` | ✅ | 完整存在 |
| 新增檔案 `UVPatchStore.h/.cpp` | ✅ | 存在，但 API 不同（見差異）|
| Selector 新增 `Mode::MultiSelect` | ✅ | `Selector.h` 第 11 行 |
| `selectedFaces` (unordered_set<int>) | ✅ | `Selector.h` 第 42 行 |
| Pick 邏輯 — 空選集加入 | ✅ | `Selector.cpp` 第 97–99 行 |
| Pick 邏輯 — 連通性 BFS 檢查 | ✅ | `IsFaceSetConnected()` 第 350–373 行 |
| Pick 邏輯 — 相鄰判斷 | ✅ | `IsAdjacentToSelection()` 第 375–384 行 |
| Boundary highlight 只畫邊界邊 | ✅ | `RebuildHighlightBuffers()` 第 266–298 行，同 orange |
| `UVMapper::Result` struct | ✅ | `UVMapper.h` 第 13–16 行，欄位完全吻合 |
| `UVMapper::Weight` enum | ✅ | Uniform / Cotangent / MeanValue |
| `Compute()` 介面 | ✅ | 簽名完全吻合 |
| `FindBoundary()` — 非單一 loop 回傳空 | ✅ | `UVMapper.cpp` 第 77–79 行 |
| `MapBoundaryToCircle()` — 累計弧長分配 | ✅ | 第 83–103 行，公式完全符合 |
| Uniform 權重 | ✅ | 第 169–171 行 |
| Cotangent 權重 clamping ±10 | ✅ | `glm::clamp<double>(wTemp, -10.0, 10.0)` 第 207 行 |
| 行列正規化 (row-normalize) | ✅ | 第 261–263 行 |
| `Eigen::SparseLU` 求解 | ✅ | 第 272–276 行 |
| `stb_image.h` | ✅ | 在 `vendor/` (spec 寫 `include/`，位置不同) |
| `tinyfiledialogs.h` | ✅ | 在 `vendor/` |
| `vendor/json.hpp` (nlohmann) | ✅ | |
| Shader `mesh_uv.vp` — `layout(location=2) in vec2` | ✅ | `mesh_uv.vp` 第 5 行 |
| UV Preview — `ImDrawList::AddTriangle()` | ✅ | `ControlWindow.cpp` 第 129 行 |
| Weight 切換 → 立即 re-compute | ✅ | `ControlWindow.cpp` 第 78–80 行 |
| JSON 格式 vertex_idx / u / v | ✅ | `UVPatchStore.cpp` 第 15 行（含在 layer 內） |
| `SaveUVPatch` / `LoadUVPatch` 按鈕 | ✅ | `ControlWindow.cpp` 第 87–88 行 |
| Load Texture → stbi_load → glTexImage2D | ✅ | `MainScene.cpp` 第 233–275 行 |

---

## 差異與偏差

### D1 ✅ MeanValue 角度計算有誤（已修正 2026-05-07）

**Spec 定義：**  
`θ_ij` 和 `φ_ij` 是**頂點 i** 在兩個三角形中，對邊 (i,j) 的夾角。

**實際程式碼（`UVMapper.cpp` 第 221–228 行）：**
```cpp
glm::vec3 vectorJK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vj));
glm::vec3 vectorIK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
double angleVI = glm::acos(glm::dot(glm::normalize(vectorIK), glm::normalize(vectorJK)));
```
此計算得到的是**第三頂點 vk 的夾角**（從 vk 望向 vi 和 vj），而非頂點 vi 的夾角。

**應該是：**
```cpp
glm::vec3 toJ = ToGlm(mesh->point(vj)) - ToGlm(mesh->point(vi));
glm::vec3 toK = ToGlm(mesh->point(vk)) - ToGlm(mesh->point(vi));
double angleVI = glm::acos(glm::dot(glm::normalize(toJ), glm::normalize(toK)));
```
> Cotangent 使用相同幾何（angle at vk）是**正確的**，因為 cotangent weights 本來就需要對面角。

---

### D2–D5 🆙 Frozen Layer 升級（spec 完成後自行擴充，非缺陷）

Spec 完成後，作者以 **frozen layer** 概念對以下四個面向做了整體升級：

#### D2 — `UVPatchStore` API 重新設計

| Spec 定義的方法 | 升級後實作 |
|---|---|
| `MergePatch(patch)` | 改為 `SaveLayers(layers, path)` |
| `GetAllUVs()` | 改為 `LoadLayers(path)` |
| `SavePatch(patch, path)` | 同上 |
| `LoadAndMerge(path)` | 同上 |
| `Clear()` | 邏輯移至 `MainScene::ClearUVs()` |

每個 confirmed patch 以 `LayerData{uvs, texturePath}` 儲存，保留獨立 texture 綁定，支援個別刪除。

#### D3 — JSON 格式升級

Spec 的單層格式仍可讀（向後相容），儲存改為多層格式：
```json
{
  "layers": [
    { "texture_path": "...", "patch": [{"vertex_idx": 42, "u": 0.31, "v": 0.72}] }
  ]
}
```

#### D4 — Shader 升級

- Spec 的 `uUseTexture` bool uniform 改為兩支獨立 shader：`mesh_uv.fp`（pending UV）與 `mesh_uv_frozen.fp`（frozen layer，用 `fragTexCoord.x < 0.0` sentinel discard）
- 每個 frozen layer 有自己的 draw pass，各自綁定不同 texture

#### D5 — `Confirm` 行為升級

- Spec：Confirm → 全域 UV map overwrite merge  
- 升級後：Confirm → `mesh->AddFrozenLayer()`（獨立 draw pass）→ 清除 pending UV，可個別刪除

---

### D6 🔄 UI 佈局差異

| Spec UI 元素 | 實際狀態 |
|---|---|
| `[Parameterize]` 按鈕（≥1 面啟用）| ❌ 不存在；weight 切換時自動觸發 |
| `[Confirm]` 按鈕在 UV Preview 區塊內 | 🔄 存在但在 "UV Actions" 獨立區塊 |
| `[Discard]` 按鈕 + modal popup | ❌ 不存在；`Clear UVs` 取代（無確認彈窗）|
| UV Preview 顯示紋理背景 | ✅ 有 texture 時顯示 `AddImage()` |
| Frozen Layers 面板 | ✅ frozen layer 升級新增，spec 未定義 |

---

### D7 📁 stb_image.h 位置

- **Spec：** `include/stb_image.h`  
- **實際：** `vendor/stb_image.h`

功能不影響，只是放置路徑不同。

---

## 未實作項目（Out of Scope 已知）

以下 spec §10 明確列為 Quiz 8 範圍外，確認未實作：
- Seam insertion
- BVH 加速
- UV 編輯（拖拉頂點）
- Multi-texture support（實際上已部分實現為多 layer）

---

## 小結

| 分類 | 數量 |
|------|------|
| 完全符合 spec | ~22 項 |
| Frozen layer 升級（spec 後自行擴充） | 4 項 (D2–D5) |
| UI 佈局差異 | 1 項 (D6) |
| 演算法偏差（已修正） | 1 項 (D1 — MeanValue 角度) |
| 位置差異（不影響功能） | 1 項 (D7) |

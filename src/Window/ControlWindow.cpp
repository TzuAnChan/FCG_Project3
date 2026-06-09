#include "ControlWindow.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <Component/Selector.h>

#include <iostream>
#include <vector>
#include <string>
#include <algorithm>

namespace CG
{
	ControlWindow::ControlWindow()
	{
		showDemoWindow = false;
	}

	auto ControlWindow::Initialize() -> bool
	{
		return true;
	}

	void ControlWindow::Display()
	{
		// ── Control Window (fixed position) ─────────────────────────────────
		ImGui::SetNextWindowPos(ImVec2(100, 90), ImGuiCond_Always);
		ImGui::Begin("Control", nullptr, ImGuiWindowFlags_NoMove);
		{
			ImGui::SetWindowFontScale(2.0f);
			ImGui::Checkbox("Demo Window", &showDemoWindow);

			ImGui::Separator();
			ImGui::RadioButton("Controls", &controlPage, 0); ImGui::SameLine();
			ImGui::RadioButton("Layers",   &controlPage, 1);
			ImGui::Separator();

			if (controlPage == 0) {
				ImGui::Text("Camera Mode");
				int camMode = (int)targetScene->GetCameraMode();
				if (ImGui::RadioButton("First Person", &camMode, 1))
					targetScene->SetCameraMode(MainScene::CameraMode::FirstPerson);
				ImGui::SameLine();
				if (ImGui::RadioButton("Orbit", &camMode, 0))
					targetScene->SetCameraMode(MainScene::CameraMode::Orbit);

				ImGui::Separator();
				ImGui::Text("Selection Mode");

				Selector* selector = targetScene->GetSelector();
				int mode = (int)selector->GetMode();
				if (ImGui::RadioButton("Face",   &mode, 0)) selector->SetMode(Selector::Mode::Face);
				ImGui::SameLine();
				if (ImGui::RadioButton("Vertex", &mode, 1)) selector->SetMode(Selector::Mode::Vertex);
				ImGui::SameLine();
				if (ImGui::RadioButton("MultiSelect", &mode, 2)) selector->SetMode(Selector::Mode::MultiSelect);

				ImGui::Separator();
				ImGui::Text("Selected");

				FaceHandle   fh = selector->GetSelectedFace();
				VertexHandle vh = selector->GetSelectedVertex();

				if (selector->GetMode() == Selector::Mode::Face)
					fh.is_valid() ? ImGui::Text("Face: %d", fh.idx()) : ImGui::Text("Face: None");
				else
					vh.is_valid() ? ImGui::Text("Vertex: %d", vh.idx()) : ImGui::Text("Vertex: None");

				ImGui::Separator();
				ImGui::Text("Highlight Colors");

				if (ImGui::ColorEdit4("Face##color", faceColor))
					selector->SetFaceColor(glm::vec4(faceColor[0], faceColor[1], faceColor[2], faceColor[3]));
				if (ImGui::ColorEdit4("Vertex##color", vertColor))
					selector->SetVertColor(glm::vec4(vertColor[0], vertColor[1], vertColor[2], vertColor[3]));

				ImGui::Separator();
				ImGui::Text("Model");
				if (ImGui::Button("Load Model")) targetScene->LoadModel();

				ImGui::Separator();
				ImGui::Text("UV Patches");
				if (ImGui::Button("Save Patch"))    targetScene->SaveUVPatch();
				if (ImGui::Button("Load Patch"))    targetScene->LoadUVPatch();
				if (ImGui::Button("Clear All UVs")) targetScene->ClearUVs();

				ImGui::Separator();
				ImGui::Text("Render Mode");
				{
					int rm = (int)targetScene->GetRenderMode();
					if (ImGui::RadioButton("Opaque", &rm, 0))
						targetScene->SetRenderMode(RenderMode::Opaque);
					ImGui::SameLine();
					if (ImGui::RadioButton("Blend", &rm, 1))
						targetScene->SetRenderMode(RenderMode::Blend);
					ImGui::SameLine();
					if (ImGui::RadioButton("Two-Pass Blend", &rm, 2))
						targetScene->SetRenderMode(RenderMode::TwoPassBlend);
					if (ImGui::RadioButton("Per-Layer Opacity", &rm, 3))
						targetScene->SetRenderMode(RenderMode::PerLayerOpacity);
				}

				bool wf = targetScene->GetShowWireframe();
				if (ImGui::Checkbox("Wireframe", &wf))
					targetScene->SetShowWireframe(wf);

				ImGui::Separator();
				{
					Selector* sel = targetScene->GetSelector();
					bool canStart = sel->GetMode() == Selector::Mode::MultiSelect
								 && !sel->GetSelectedFaces().empty();
					if (!canStart) ImGui::BeginDisabled();
					if (ImGui::Button("+ New Texture")) {
						showWorkflow = true;
						pendingWeight = 0;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						targetScene->Parameterize(UVMapper::Weight::MeanValue);
						uvBaseUVs     = targetScene->GetPendingUV().uvs;
						RecomputeUVCentroid();
						uvRotationDeg = 0.0f;
						uvTranslation = {0.0f, 0.0f};
						uvScale       = 1.0f;
						uvRepeat      = {1.0f, 1.0f};
						uvFlipH       = false;
						uvFlipV       = false;
						targetScene->GetMesh()->SetPendingRepeat({1.0f, 1.0f});
					}
					if (!canStart) ImGui::EndDisabled();

					ImGui::Separator();
					ImGui::Text("Batch Select");
					{
						bool pendingUVActive = (showWorkflow || pendingTexID != 0);
						if (pendingUVActive) ImGui::BeginDisabled();
						if (ImGui::Button("Edge Ring Select"))
							targetScene->ActivateRingTool();
						if (pendingUVActive) ImGui::EndDisabled();
					}
				}
			} else {
				// Page 1: Frozen Layers
				// List order: ascending index (L0 at top, L(n-1) at bottom).
				// L(n-1) renders on top in 3D; 
				ImGui::Text("Frozen Layers");
				ImGui::Separator();
				const auto& layers = targetScene->GetFrozenLayers();
				int n = (int)layers.size();
				bool hasPending = (pendingTexID != 0 || showWorkflow);

				auto doReEdit = [&](int i) {
					pendingSourceIndex = i;
					UVEditInfo info    = targetScene->ReEditLayer(i);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;  // Custom: preserve existing vertex layout
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = info.baseUVs;
					RecomputeUVCentroid();
					uvRotationDeg = info.rotationDeg;
					uvTranslation = info.translation;
					uvScale       = info.scale;
					uvRepeat      = info.uvRepeat;
					uvFlipH       = info.flipH;
					uvFlipV       = info.flipV;
					ApplyUVTransform();
				};

				const ImGuiPayload* activePayload = ImGui::GetDragDropPayload();
				bool isDragging = activePayload && activePayload->IsDataType("LAYER_DND");

				auto drawInsertLine = [&](float y) {
					ImDrawList* dl = ImGui::GetWindowDrawList();
					float x0 = ImGui::GetWindowPos().x + 20.0f;
					float x1 = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 20.0f;
					dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), IM_COL32(255, 200, 50, 255), 2.0f);
				};

				int moveFrom = -1, moveTo = -1;

				// Gap widget between rows.
				// insertDI=0 before L0, insertDI=k between L(k-1) and L(k), insertDI=n after L(n-1).
				// moveTo = (insertDI > afrom) ? insertDI-1 : insertDI  — adjacent gaps are no-ops.
				auto gapTarget = [&](int insertDI) {
					ImGui::PushID(2000 + insertDI);
					float gapY = ImGui::GetCursorScreenPos().y;
					ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, 16.0f));
					if (isDragging) {
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
							drawInsertLine(gapY + 8.0f);
						if (ImGui::BeginDragDropTarget()) {
							if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("LAYER_DND")) {
								int afrom = *(const int*)p->Data;
								int ato   = (insertDI > afrom) ? insertDI - 1 : insertDI;
								ato = std::max(0, std::min(n - 1, ato));
								moveFrom = afrom;
								moveTo   = ato;
							}
							ImGui::EndDragDropTarget();
						}
					}
					ImGui::PopID();
				};

				int deleteIdx = -1;

				if (n == 0 && !hasPending) {
					ImGui::TextDisabled("(no layers)");
				} else {
					if (n > 0) {
						gapTarget(0);

						for (int i = 0; i < n; i++) {
							std::string texName = "(no texture)";
							if (!layers[i].texturePath.empty()) {
								size_t pos = layers[i].texturePath.find_last_of("/\\");
								texName = (pos == std::string::npos)
									? layers[i].texturePath
									: layers[i].texturePath.substr(pos + 1);
							}

							ImGui::PushID(i);

							ImGui::TextUnformatted("==");
							if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
								ImGui::SetDragDropPayload("LAYER_DND", &i, sizeof(int));
								ImGui::Text("Layer %d", i);
								ImGui::EndDragDropSource();
							}
							ImGui::SameLine();

							std::string rowLabel = "Layer " + std::to_string(i) + " - " + texName;
							if (ImGui::Selectable(rowLabel.c_str(), false,
							                      ImGuiSelectableFlags_AllowOverlap)) {
								if (hasPending) {
									reEditTargetIndex = i;
									showDiscardModal  = true;
								} else {
									doReEdit(i);
								}
							}

							ImGui::SameLine();
							if (ImGui::Button(("Delete##" + std::to_string(i)).c_str()))
								deleteIdx = i;

							float op = layers[i].opacity;
							ImGui::SetNextItemWidth(180.0f);
							if (ImGui::DragFloat("Opacity", &op, 0.01f, 0.0f, 1.0f, "%.2f"))
								targetScene->SetFrozenLayerOpacity(i, op);
							bool tint = layers[i].tintEnabled;
							if (ImGui::Checkbox("Tint", &tint))
								targetScene->SetFrozenLayerTint(i, tint, layers[i].baseColor);
							ImGui::SameLine();
							glm::vec3 col = layers[i].baseColor;
							ImGui::SetNextItemWidth(120.0f);
							if (ImGui::ColorEdit3("Base", &col.x, ImGuiColorEditFlags_NoInputs))
								targetScene->SetFrozenLayerTint(i, layers[i].tintEnabled, col);

							ImGui::PopID();

							gapTarget(i + 1);
						}
					}

					// Pending row at bottom (index n, renders on top of all frozen layers)
					if (hasPending) {
						std::string pName;
						if (pendingTexPath.empty()) {
							pName = "(no texture)";
						} else {
							size_t pos = pendingTexPath.find_last_of("/\\");
							pName = (pos == std::string::npos)
								? pendingTexPath
								: pendingTexPath.substr(pos + 1);
						}
						ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.2f, 1.0f));
						ImGui::Text("   [EDITING] %s", pName.c_str());
						ImGui::PopStyleColor();
					}
				}

				if (deleteIdx >= 0) {
					if      (pendingSourceIndex == deleteIdx) pendingSourceIndex = -1;
					else if (pendingSourceIndex >  deleteIdx) pendingSourceIndex--;
					targetScene->RemoveFrozenLayer(deleteIdx);
				}

				if (moveFrom >= 0 && moveTo >= 0 && moveFrom != moveTo) {
					if      (pendingSourceIndex == moveFrom) pendingSourceIndex = moveTo;
					else if (moveFrom < moveTo && pendingSourceIndex > moveFrom
					                           && pendingSourceIndex <= moveTo) pendingSourceIndex--;
					else if (moveFrom > moveTo && pendingSourceIndex >= moveTo
					                           && pendingSourceIndex <  moveFrom) pendingSourceIndex++;
					targetScene->MoveFrozenLayer(moveFrom, moveTo);
				}
			}
		}
		ImGui::End();

		// ── Texture Workflow Window (floating, anchored on-screen, 1.5x font) ──
		if (showWorkflow) {
			bool p_open = true;
			ImGui::SetNextWindowPos(ImVec2(2297, 26), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(786, 1359), ImGuiCond_FirstUseEver);
			ImGui::Begin("Texture Workflow", &p_open, ImGuiWindowFlags_NoCollapse);
			ImGui::SetWindowFontScale(2.0f);

			// Canvas
			ImVec2 canvasPos = ImGui::GetCursorScreenPos();
			ImVec2 avail     = ImGui::GetContentRegionAvail();
			float  size      = std::min(avail.x, avail.y - 110.0f);
			if (size < 100.0f) size = 200.0f;
			ImVec2 canvasEnd = ImVec2(canvasPos.x + size, canvasPos.y + size);

			ImDrawList* dl = ImGui::GetWindowDrawList();

			// Register interactive area first so interaction runs before drawing
			ImGui::InvisibleButton("uv_canvas", ImVec2(size, size));

			if (pendingTexID != 0) {
				ImVec2 mousePos = ImGui::GetMousePos();

				// Hover detection (only when not dragging)
				if (draggingVertIdx == -1) {
					if (ImGui::IsItemHovered()) {
						const auto& uvMap         = targetScene->GetPendingUV().uvs;
						const auto& boundaryVerts = targetScene->GetPendingUV().boundaryVerts;
						float bestDist2 = 8.0f * 8.0f;
						hoveredVertIdx = -1;
						for (const auto& kv : uvMap) {
							if (kv.second.x < 0) continue;
							// Non-Custom: only boundary vertices are hoverable
							if (pendingWeight != 3 && boundaryVerts.count(kv.first) == 0) continue;
							float sx = canvasPos.x + (kv.second.x - panOffset.x) * size * zoomScale;
							float sy = canvasPos.y + (kv.second.y - panOffset.y) * size * zoomScale;
							float dx = mousePos.x - sx;
							float dy = mousePos.y - sy;
							float d2 = dx * dx + dy * dy;
							if (d2 < bestDist2) {
								bestDist2 = d2;
								hoveredVertIdx = kv.first;
							}
						}
					} else {
						hoveredVertIdx = -1;
					}
				}

				// Start drag
				if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
				    && hoveredVertIdx != -1)
				{
					draggingVertIdx = hoveredVertIdx;
				}

				// Drag in progress
				if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && draggingVertIdx != -1) {
					glm::vec2 finalUV = {
						glm::clamp(panOffset.x + (mousePos.x - canvasPos.x) / (size * zoomScale), 0.0f, 1.0f),
						glm::clamp(panOffset.y + (mousePos.y - canvasPos.y) / (size * zoomScale), 0.0f, 1.0f)
					};
					// Update base UV via inverse transform, then re-apply all transforms
					uvBaseUVs[draggingVertIdx] = InverseTransformUV(finalUV);
					ApplyUVTransform();
					hoveredVertIdx = draggingVertIdx;
					if (pendingWeight != 3) {
						// Non-Custom: re-solve interior each frame while dragging boundary
						targetScene->ResolveInteriorWithCurrentBoundary(
							(UVMapper::Weight)pendingWeight);
						// Sync baseUVs for all vertices after interior re-solve
						const auto& uvMap = targetScene->GetPendingUV().uvs;
						for (const auto& kv : uvMap) {
							if (kv.second.x < 0) continue;
							uvBaseUVs[kv.first] = InverseTransformUV(kv.second);
						}
					}
				}

				// End drag
				if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
					draggingVertIdx = -1;
					hoveredVertIdx  = -1;
				}

				// Scroll to zoom (mouse-centered)
				if (ImGui::IsItemHovered()) {
					float wheel = ImGui::GetIO().MouseWheel;
					if (wheel != 0.0f) {
						float oldZoom = zoomScale;
						zoomScale *= (wheel > 0.0f ? 1.15f : 1.0f / 1.15f);
						zoomScale = glm::clamp(zoomScale, 1.0f, 10.0f);
						if (zoomScale <= 1.0f) {
							panOffset = glm::vec2(0.0f, 0.0f);
						} else {
							ImVec2 mouse = ImGui::GetMousePos();
							float uvX = panOffset.x + (mouse.x - canvasPos.x) / (size * oldZoom);
							float uvY = panOffset.y + (mouse.y - canvasPos.y) / (size * oldZoom);
							panOffset.x = uvX - (mouse.x - canvasPos.x) / (size * zoomScale);
							panOffset.y = uvY - (mouse.y - canvasPos.y) / (size * zoomScale);
							float maxOff = 1.0f - 1.0f / zoomScale;
							panOffset.x = glm::clamp(panOffset.x, 0.0f, maxOff);
							panOffset.y = glm::clamp(panOffset.y, 0.0f, maxOff);
						}
					}
				}
			}

			// Draw after interaction so circles reflect updated UV positions this frame
			dl->PushClipRect(canvasPos, canvasEnd, true);
			if (pendingTexID != 0) {
				ImVec2 imgMin(canvasPos.x + (0.0f - panOffset.x) * size * zoomScale,
				              canvasPos.y + (0.0f - panOffset.y) * size * zoomScale);
				ImVec2 imgMax(canvasPos.x + (1.0f - panOffset.x) * size * zoomScale,
				              canvasPos.y + (1.0f - panOffset.y) * size * zoomScale);
				dl->AddImage((ImTextureID)(intptr_t)pendingTexID, imgMin, imgMax);

				const auto& uvMap = targetScene->GetPendingUV().uvs;
				TriMesh* mesh = targetScene->GetMesh();
				for (auto fh : mesh->faces()) {
					TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(fh);
					VertexHandle vh0 = *it++, vh1 = *it++, vh2 = *it;
					auto i0 = uvMap.find(vh0.idx());
					auto i1 = uvMap.find(vh1.idx());
					auto i2 = uvMap.find(vh2.idx());
					if (i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) continue;
					if (i0->second.x < 0 || i1->second.x < 0 || i2->second.x < 0) continue;
					ImVec2 p0(canvasPos.x + (i0->second.x - panOffset.x) * size * zoomScale,
					          canvasPos.y + (i0->second.y - panOffset.y) * size * zoomScale);
					ImVec2 p1(canvasPos.x + (i1->second.x - panOffset.x) * size * zoomScale,
					          canvasPos.y + (i1->second.y - panOffset.y) * size * zoomScale);
					ImVec2 p2(canvasPos.x + (i2->second.x - panOffset.x) * size * zoomScale,
					          canvasPos.y + (i2->second.y - panOffset.y) * size * zoomScale);
					dl->AddTriangle(p0, p1, p2, IM_COL32(0, 230, 80, 200));
				}

				// Visual feedback: hover (white outline) and drag (orange fill)
				// Drawn after MoveUVVertex so circles show the updated position this frame
				auto drawVertCircle = [&](int idx, bool filled) {
					auto it = uvMap.find(idx);
					if (it == uvMap.end() || it->second.x < 0) return;
					float sx = canvasPos.x + (it->second.x - panOffset.x) * size * zoomScale;
					float sy = canvasPos.y + (it->second.y - panOffset.y) * size * zoomScale;
					if (filled)
						dl->AddCircleFilled(ImVec2(sx, sy), 6.0f, IM_COL32(255, 140, 0, 255));
					else
						dl->AddCircle(ImVec2(sx, sy), 6.0f, IM_COL32(255, 255, 255, 220), 0, 1.5f);
				};
				if (hoveredVertIdx  != -1) drawVertCircle(hoveredVertIdx,  false);
				if (draggingVertIdx != -1) drawVertCircle(draggingVertIdx, true);
			} else {
				dl->AddRectFilled(canvasPos, canvasEnd, IM_COL32(40, 40, 40, 255));
			}
			dl->PopClipRect();
			dl->AddRect(canvasPos, canvasEnd, IM_COL32(180, 180, 180, 255));

			// Load Texture button
			if (ImGui::Button("Load Texture")) {
				GLuint id = targetScene->LoadTexture();
				if (id != 0) {
					pendingTexID   = id;
					pendingTexPath = targetScene->GetCurrentTexturePath();
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = targetScene->GetPendingUV().uvs;
					RecomputeUVCentroid();
					uvRotationDeg = 0.0f;
					uvTranslation = {0.0f, 0.0f};
					uvScale       = 1.0f;
					uvRepeat      = {1.0f, 1.0f};
					uvFlipH       = false;
					uvFlipV       = false;
					targetScene->GetMesh()->SetPendingRepeat({1.0f, 1.0f});
				}
			}

			// Weight + Confirm/Discard (visible only after texture loaded)
			if (pendingTexID != 0) {
				ImGui::Separator();
				ImGui::Text("Transform");

				bool transformChanged = false;
				if (ImGui::DragFloat("Rotation (deg)", &uvRotationDeg, 0.5f))
					transformChanged = true;

				float transArr[2] = {uvTranslation.x, uvTranslation.y};
				if (ImGui::DragFloat2("Translation", transArr, 0.001f)) {
					uvTranslation.x = transArr[0];
					uvTranslation.y = transArr[1];
					transformChanged = true;
				}
				if (ImGui::DragFloat("Scale", &uvScale, 0.01f, 0.01f, 10.0f))
					transformChanged = true;
				if (ImGui::DragFloat("Repeat U", &uvRepeat.x, 0.1f, 0.1f, 20.0f, "%.1f"))
					targetScene->GetMesh()->SetPendingRepeat(uvRepeat);
				if (ImGui::DragFloat("Repeat V", &uvRepeat.y, 0.1f, 0.1f, 20.0f, "%.1f"))
					targetScene->GetMesh()->SetPendingRepeat(uvRepeat);

				if (transformChanged)
					ApplyUVTransform();

				if (ImGui::Button("Flip H")) { uvFlipH = !uvFlipH; ApplyUVTransform(); }
				ImGui::SameLine();
				if (ImGui::Button("Flip V")) { uvFlipV = !uvFlipV; ApplyUVTransform(); }
				ImGui::SameLine();
				if (ImGui::Button("Reset Transform")) {
					uvRotationDeg = 0.0f;
					uvTranslation = {0.0f, 0.0f};
					uvScale       = 1.0f;
					uvRepeat      = {1.0f, 1.0f};
					uvFlipH       = false;
					uvFlipV       = false;
					targetScene->GetMesh()->SetPendingRepeat(uvRepeat);
					ApplyUVTransform();
				}

				ImGui::Separator();
				int prevWeight = pendingWeight;
				ImGui::RadioButton("MeanValue", &pendingWeight, 0); ImGui::SameLine();
				ImGui::RadioButton("Uniform",   &pendingWeight, 1); ImGui::SameLine();
				ImGui::RadioButton("Cotangent", &pendingWeight, 2); ImGui::SameLine();
				ImGui::RadioButton("Custom",    &pendingWeight, 3);
				if (pendingWeight != prevWeight) {
					if (pendingWeight != 3) {
						targetScene->Parameterize((UVMapper::Weight)pendingWeight);
						uvBaseUVs = targetScene->GetPendingUV().uvs;
						RecomputeUVCentroid();
					}
					// Switching to Custom: no recompute, positions unchanged
				}

				ImGui::Separator();
				if (ImGui::Button("Confirm")) {
					if (pendingSourceIndex >= 0) {
						showConfirmEditModal = true;
					} else {
						UVEditInfo info;
						info.baseUVs     = uvBaseUVs;
						info.rotationDeg = uvRotationDeg;
						info.translation = uvTranslation;
						info.scale       = uvScale;
						info.uvRepeat    = uvRepeat;
						info.flipH       = uvFlipH;
						info.flipV       = uvFlipV;
						targetScene->ConfirmUV(info);
						pendingTexID   = 0;
						pendingTexPath = "";
						pendingWeight  = 0;
						hoveredVertIdx  = -1;
						draggingVertIdx = -1;
						zoomScale = 1.0f;
						panOffset = glm::vec2(0.0f, 0.0f);
						uvBaseUVs.clear();
						uvRotationDeg = 0.0f;
						uvTranslation = {0.0f, 0.0f};
						uvScale       = 1.0f;
						uvRepeat      = {1.0f, 1.0f};
						uvFlipH       = false;
						uvFlipV       = false;
						showWorkflow   = false;
					}
				}
				ImGui::SameLine();
				if (ImGui::Button("Discard")) showDiscardModal = true;
			}

			ImGui::End();
			if (!p_open) showDiscardModal = true;
		}

		// ── Discard confirmation modal (fixed position, 1.5x font) ──────────
		if (showDiscardModal)
			ImGui::OpenPopup("DiscardWorkflow?");

		ImGui::SetNextWindowPos(ImVec2(1110, 700), ImGuiCond_Always);
		if (ImGui::BeginPopupModal("DiscardWorkflow?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::SetWindowFontScale(1.5f);
			ImGui::Text("Discard this session?");
			ImGui::Text("The loaded texture and UV data will be cleared.");
			ImGui::Separator();
			if (ImGui::Button("Cancel")) {
				showDiscardModal = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Discard")) {
				targetScene->DiscardPendingUV();
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				pendingSourceIndex   = -1;
				showWorkflow         = false;
				showDiscardModal     = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				uvBaseUVs.clear();
				uvRotationDeg = 0.0f;
				uvTranslation = {0.0f, 0.0f};
				uvScale       = 1.0f;
				uvRepeat      = {1.0f, 1.0f};
				uvFlipH       = false;
				uvFlipV       = false;
				ImGui::CloseCurrentPopup();

				if (reEditTargetIndex >= 0) {
					int target        = reEditTargetIndex;
					reEditTargetIndex = -1;
					pendingSourceIndex = target;
					UVEditInfo info    = targetScene->ReEditLayer(target);
					showWorkflow   = true;
					pendingTexID   = targetScene->GetMesh()->GetTexID();
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = 3;
					zoomScale = 1.0f;
					panOffset = glm::vec2(0.0f, 0.0f);
					uvBaseUVs     = info.baseUVs;
					RecomputeUVCentroid();
					uvRotationDeg = info.rotationDeg;
					uvTranslation = info.translation;
					uvScale       = info.scale;
					uvRepeat      = info.uvRepeat;
					uvFlipH       = info.flipH;
					uvFlipV       = info.flipV;
					ApplyUVTransform();
				}
			}
			ImGui::EndPopup();
		}

		// ── Confirm Edit modal (re-edit only) ──────────────────────────────
		if (showConfirmEditModal)
			ImGui::OpenPopup("ConfirmEdit?");

		ImGui::SetNextWindowPos(ImVec2(1110, 700), ImGuiCond_Always);
		if (ImGui::BeginPopupModal("ConfirmEdit?", nullptr,
		                           ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::SetWindowFontScale(1.5f);
			ImGui::Text("Apply changes to Layer %d, or add as a new layer?",
			            pendingSourceIndex);
			ImGui::Separator();

			if (ImGui::Button("Replace Layer")) {
				UVEditInfo info;
				info.baseUVs     = uvBaseUVs;
				info.rotationDeg = uvRotationDeg;
				info.translation = uvTranslation;
				info.scale       = uvScale;
				info.uvRepeat    = uvRepeat;
				info.flipH       = uvFlipH;
				info.flipV       = uvFlipV;
				targetScene->UpdateFrozenLayer(pendingSourceIndex, info);
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				pendingSourceIndex   = -1;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				uvBaseUVs.clear();
				uvRotationDeg = 0.0f;
				uvTranslation = {0.0f, 0.0f};
				uvScale       = 1.0f;
				uvRepeat      = {1.0f, 1.0f};
				uvFlipH       = false;
				uvFlipV       = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Add as New")) {
				targetScene->SetFrozenLayerVisible(pendingSourceIndex, true);
				pendingSourceIndex = -1;
				UVEditInfo info;
				info.baseUVs     = uvBaseUVs;
				info.rotationDeg = uvRotationDeg;
				info.translation = uvTranslation;
				info.scale       = uvScale;
				info.uvRepeat    = uvRepeat;
				info.flipH       = uvFlipH;
				info.flipV       = uvFlipV;
				targetScene->ConfirmUV(info);
				pendingTexID         = 0;
				pendingTexPath       = "";
				pendingWeight        = 0;
				showWorkflow         = false;
				showConfirmEditModal = false;
				hoveredVertIdx  = -1;
				draggingVertIdx = -1;
				zoomScale = 1.0f;
				panOffset = glm::vec2(0.0f, 0.0f);
				uvBaseUVs.clear();
				uvRotationDeg = 0.0f;
				uvTranslation = {0.0f, 0.0f};
				uvScale       = 1.0f;
				uvRepeat      = {1.0f, 1.0f};
				uvFlipH       = false;
				uvFlipV       = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				showConfirmEditModal = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}

		// ── Edge Ring hint overlay (bottom-center, non-interactive) ────────
		EdgeRingTool::State ringState = targetScene->GetRingToolState();
		bool ringErr = targetScene->ConsumeRingError();
		if (ringState != EdgeRingTool::State::Idle) {
			const ImGuiViewport* vp = ImGui::GetMainViewport();
			ImVec2 pos(vp->WorkPos.x + vp->WorkSize.x * 0.5f,
			           vp->WorkPos.y + vp->WorkSize.y - 40.0f);
			ImGui::SetNextWindowPos(pos, ImGuiCond_Always, ImVec2(0.5f, 1.0f));
			ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
				| ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs
				| ImGuiWindowFlags_NoNav  | ImGuiWindowFlags_NoBackground
				| ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing
				| ImGuiWindowFlags_AlwaysAutoResize;
			ImGui::Begin("##RingHint", nullptr, flags);
			ImGui::SetWindowFontScale(2.0f);
			if (ringErr) {
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Ring failed - try different seed points");
			} else if (ringState == EdgeRingTool::State::PickingSeeds) {
				ImGui::TextUnformatted("Click vertices to add seed points  |  Enter: compute ring  |  Esc: cancel");
			} else {
				ImGui::TextUnformatted("Tab: switch side  |  Enter: confirm selection  |  Esc: cancel");
			}
			ImGui::End();
		}

		if (showDemoWindow)
			ImGui::ShowDemoWindow(&showDemoWindow);
	}

	void ControlWindow::RecomputeUVCentroid()
	{
		uvCentroid = {0.0f, 0.0f};
		int count = 0;
		for (const auto& kv : uvBaseUVs) {
			if (kv.second.x < 0) continue;
			uvCentroid.x += kv.second.x;
			uvCentroid.y += kv.second.y;
			count++;
		}
		if (count > 0) {
			uvCentroid.x /= (float)count;
			uvCentroid.y /= (float)count;
		}
	}

	void ControlWindow::ApplyUVTransform()
	{
		if (uvBaseUVs.empty()) return;

		float rad  = glm::radians(uvRotationDeg);
		float cosA = glm::cos(rad);
		float sinA = glm::sin(rad);

		std::unordered_map<int, glm::vec2> result;
		result.reserve(uvBaseUVs.size());
		for (const auto& kv : uvBaseUVs) {
			if (kv.second.x < 0) continue;
			glm::vec2 p = kv.second - uvCentroid;
			if (uvFlipH) p.x = -p.x;
			if (uvFlipV) p.y = -p.y;
			glm::vec2 rotated = {p.x * cosA - p.y * sinA,
			                     p.x * sinA + p.y * cosA};
			rotated *= uvScale;
			rotated += uvCentroid;
			rotated += uvTranslation;
			result[kv.first] = rotated;
		}
		// Single buffer rebuild for the whole patch (was one per vertex → O(N·meshFaces)).
		targetScene->MoveUVVertices(result);
	}

	glm::vec2 ControlWindow::InverseTransformUV(glm::vec2 finalUV) const
	{
		if (uvBaseUVs.empty()) return finalUV;

		float rad  = glm::radians(-uvRotationDeg);  // inverse rotation
		float cosA = glm::cos(rad);
		float sinA = glm::sin(rad);

		glm::vec2 p = finalUV - uvTranslation;
		p -= uvCentroid;
		if (uvScale != 0.0f) p /= uvScale;
		glm::vec2 unrotated = {p.x * cosA - p.y * sinA,
		                       p.x * sinA + p.y * cosA};
		if (uvFlipH) unrotated.x = -unrotated.x;
		if (uvFlipV) unrotated.y = -unrotated.y;
		unrotated += uvCentroid;
		return unrotated;
	}
}

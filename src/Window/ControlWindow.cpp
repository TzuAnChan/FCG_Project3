#include "ControlWindow.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>
#include <Component/Selector.h>

#include <iostream>
#include <vector>
#include <string>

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
				{
					Selector* sel = targetScene->GetSelector();
					bool canStart = sel->GetMode() == Selector::Mode::MultiSelect
								 && !sel->GetSelectedFaces().empty();
					if (!canStart) ImGui::BeginDisabled();
					if (ImGui::Button("+ New Texture")) showWorkflow = true;
					if (!canStart) ImGui::EndDisabled();
				}
			} else {
				// Page 2: Frozen Layers
				ImGui::Text("Frozen Layers");
				ImGui::Separator();
				const auto& layers = targetScene->GetFrozenLayers();
				if (layers.empty()) {
					ImGui::TextDisabled("(no layers)");
				} else {
					int deleteIdx = -1;
					for (int i = 0; i < (int)layers.size(); i++) {
						std::string texName = "(no texture)";
						if (!layers[i].texturePath.empty()) {
							size_t pos = layers[i].texturePath.find_last_of("/\\");
							texName = (pos == std::string::npos)
								? layers[i].texturePath
								: layers[i].texturePath.substr(pos + 1);
						}
						ImGui::Text("Layer %d - %s", i, texName.c_str());
						ImGui::SameLine();
						if (ImGui::Button(("Delete##" + std::to_string(i)).c_str()))
							deleteIdx = i;
					}
					if (deleteIdx >= 0)
						targetScene->RemoveFrozenLayer(deleteIdx);
				}
			}
		}
		ImGui::End();

		// ── Texture Workflow Window (fixed position, 1.5x font) ──────────────
		if (showWorkflow) {
			bool p_open = true;
			ImGui::SetNextWindowPos(ImVec2(1930, 80), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(360, 480), ImGuiCond_FirstUseEver);
			ImGui::Begin("Texture Workflow", &p_open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
			ImGui::SetWindowFontScale(1.5f);

			// Canvas
			ImVec2 canvasPos = ImGui::GetCursorScreenPos();
			ImVec2 avail     = ImGui::GetContentRegionAvail();
			float  size      = std::min(avail.x, avail.y - 110.0f);
			if (size < 100.0f) size = 200.0f;
			ImVec2 canvasEnd = ImVec2(canvasPos.x + size, canvasPos.y + size);

			ImDrawList* dl = ImGui::GetWindowDrawList();
			if (pendingTexID != 0)
				dl->AddImage((ImTextureID)(intptr_t)pendingTexID, canvasPos, canvasEnd);
			else
				dl->AddRectFilled(canvasPos, canvasEnd, IM_COL32(40, 40, 40, 255));
			dl->AddRect(canvasPos, canvasEnd, IM_COL32(180, 180, 180, 255));

			if (pendingTexID != 0) {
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
					ImVec2 p0(canvasPos.x + i0->second.x * size, canvasPos.y + (1.0f - i0->second.y) * size);
					ImVec2 p1(canvasPos.x + i1->second.x * size, canvasPos.y + (1.0f - i1->second.y) * size);
					ImVec2 p2(canvasPos.x + i2->second.x * size, canvasPos.y + (1.0f - i2->second.y) * size);
					dl->AddTriangle(p0, p1, p2, IM_COL32(0, 230, 80, 200));
				}
			}

			ImGui::Dummy(ImVec2(size, size));

			// Load Texture button
			if (ImGui::Button("Load Texture")) {
				GLuint id = targetScene->LoadTexture();
				if (id != 0) {
					pendingTexID   = id;
					pendingTexPath = targetScene->GetCurrentTexturePath();
					pendingWeight  = -1;
				}
			}

			// Weight + Confirm/Discard (visible only after texture loaded)
			if (pendingTexID != 0) {
				ImGui::Separator();
				int prevWeight = pendingWeight;
				ImGui::RadioButton("Uniform",   &pendingWeight, 0); ImGui::SameLine();
				ImGui::RadioButton("Cotangent", &pendingWeight, 1); ImGui::SameLine();
				ImGui::RadioButton("MeanValue", &pendingWeight, 2);
				if (pendingWeight != prevWeight && pendingWeight >= 0)
					targetScene->Parameterize((UVMapper::Weight)pendingWeight);

				ImGui::Separator();
				if (pendingWeight < 0) ImGui::BeginDisabled();
				if (ImGui::Button("Confirm")) {
					targetScene->ConfirmUV();
					pendingTexID   = 0;
					pendingTexPath = "";
					pendingWeight  = -1;
					showWorkflow   = false;
				}
				if (pendingWeight < 0) ImGui::EndDisabled();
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
				pendingTexID     = 0;
				pendingTexPath   = "";
				pendingWeight    = -1;
				showWorkflow     = false;
				showDiscardModal = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}

		if (showDemoWindow)
			ImGui::ShowDemoWindow(&showDemoWindow);
	}
}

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
		ImGui::Begin("Control");
		{
			ImGui::SetWindowFontScale(2.0f);
			ImGui::Checkbox("Demo Window", &showDemoWindow);

			ImGui::Separator();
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
			ImGui::Text("UV Parameterization");
			ImGui::RadioButton("Uniform", &uvWeight, 0); ImGui::SameLine();
			ImGui::RadioButton("Cotangent", &uvWeight, 1); ImGui::SameLine();
			ImGui::RadioButton("MeanValue", &uvWeight, 2);
			if (ImGui::Button("Parameterize")) {
				targetScene->Parameterize((UVMapper::Weight)uvWeight);
			}

			ImGui::Separator();
			ImGui::Text("UV Actions");
			if (ImGui::Button("Confirm UV"))   targetScene->ConfirmUV();
			if (ImGui::Button("Clear UVs"))    targetScene->ClearUVs();
			if (ImGui::Button("Load Texture")) targetScene->LoadTexture();
			if (ImGui::Button("Save Patch"))   targetScene->SaveUVPatch();
			if (ImGui::Button("Load Patch"))   targetScene->LoadUVPatch();
		}
		ImGui::End();

		if (showDemoWindow)
			ImGui::ShowDemoWindow(&showDemoWindow);
	}
}

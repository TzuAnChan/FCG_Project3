#pragma once

#include <Scene/MainScene.h>
#include <glm/glm.hpp>
#include <string>

namespace CG
{
	class ControlWindow
	{
	public:
		ControlWindow();

		auto Initialize() -> bool;
		void Display();

	private:
		bool showDemoWindow;
		float faceColor[4] = { 1.0f, 0.6f, 0.0f, 1.0f };
		float vertColor[4] = { 0.2f, 1.0f, 0.8f, 1.0f };

		int         controlPage      = 0;    // 0=Controls, 1=Layers
		bool        showWorkflow     = false;
		GLuint      pendingTexID     = 0;
		std::string pendingTexPath;
		int         pendingWeight    = -1;   // -1 = none selected
		bool        showDiscardModal = false;

	private:
		MainScene* targetScene;

	public:
		void SetTargetScene(MainScene* scene)
		{
			targetScene = scene;
		}
	};
}

#pragma once

#include <Scene/MainScene.h>
#include <glm/glm.hpp>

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
		int uvWeight = 0;  // 0=Uniform, 1=Cotangent, 2=MeanValue

	private:
		MainScene* targetScene;

	public:
		void SetTargetScene(MainScene* scene)
		{
			targetScene = scene;
		}
	};
}

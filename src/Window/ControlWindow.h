#pragma once

#include <Scene/MainScene.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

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

		int         controlPage       = 0;
		bool        showWorkflow      = false;
		GLuint      pendingTexID      = 0;
		std::string pendingTexPath;
		int         pendingWeight     = 0;
		bool        showDiscardModal  = false;

		int         pendingSourceIndex   = -1;
		int         reEditTargetIndex    = -1;
		bool        showConfirmEditModal = false;

		int hoveredVertIdx  = -1;
		int draggingVertIdx = -1;
		float     zoomScale = 1.0f;          // 1.0 = fit-to-canvas (minimum), max 10.0
		glm::vec2 panOffset = {0.0f, 0.0f};  // UV coordinate at canvas top-left

		// UV transform state
		std::unordered_map<int, glm::vec2> uvBaseUVs;
		glm::vec2 uvCentroid    = {0.0f, 0.0f};  // cached; recomputed only on full base re-snapshot
		float     uvRotationDeg = 0.0f;
		glm::vec2 uvTranslation = {0.0f, 0.0f};
		float     uvScale       = 1.0f;
		glm::vec2 uvRepeat      = {1.0f, 1.0f};
		bool      uvFlipH       = false;
		bool      uvFlipV       = false;

	private:
		void RecomputeUVCentroid();
		void ApplyUVTransform();
		glm::vec2 InverseTransformUV(glm::vec2 finalUV) const;

	private:
		MainScene* targetScene;

	public:
		void SetTargetScene(MainScene* scene)
		{
			targetScene = scene;
		}
	};
}

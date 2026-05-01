#pragma once

#include <array>
#include <string>
#include <map>
#include <vector>

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <Component/Camera.h>
#include <Component/TriMesh.h>

constexpr auto PARTSNUM = 18;

namespace CG
{
	class MainScene
	{
	public:
		MainScene();
		~MainScene();

		auto Initialize() -> bool;
		void Update(double dt);
		void Render();

		void OnResize(int width, int height);
		void OnKeyboard(int key, int action);

	private:
		auto LoadScene() -> bool;

	private:
		Camera* camera;

		TriMesh* mesh;

	private:
		// Orbit camera state
		float azimuth = 45.0f;
		float elevation = 20.0f;
		float distance = 1.0f;

		// Cached matrices for ray casting (Task 7)
		glm::mat4 lastView = glm::mat4(1.0f);
		glm::mat4 lastProj = glm::mat4(1.0f);
	};
}



#include "MainScene.h"

namespace CG
{
	MainScene::MainScene()
	{
		camera = nullptr;
		mesh = nullptr;
	}

	MainScene::~MainScene()
	{
	}

	auto MainScene::Initialize() -> bool
	{
		return LoadScene();
	}

	void MainScene::Update(double dt)
	{

	}

	void MainScene::Render()
	{
		float azimuthRad = glm::radians(azimuth);
		float elevationRad = glm::radians(elevation);
		glm::vec3 eye = glm::vec3(0);
		eye.x = distance * glm::cos(elevationRad) * glm::sin(azimuthRad);
		eye.y = distance * glm::sin(elevationRad);
		eye.z = distance * glm::cos(elevationRad) * glm::cos(azimuthRad);
		camera->LookAt(eye, { 0,0,0 }, { 0,1,0 });

		glClearColor(0.0, 0.0, 0.0, 1); //black screen
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		mesh->Render(camera->GetProjectionMatrix(), camera->GetViewMatrix());

		glDepthMask(GL_FALSE);
		selector->Render(lastProj, lastView);
		glDepthMask(GL_TRUE);

		lastView = camera->GetViewMatrix();
		lastProj = camera->GetProjectionMatrix();
	}

	void MainScene::OnResize(int width, int height)
	{
		std::cout << "MainScene Resize: " << width << " " << height << std::endl;
	}

	void MainScene::OnKeyboard(int key, int action)
	{
		std::cout << "MainScene OnKeyboard: " << key << " " << action << std::endl;		
	}
	
	void MainScene::OnMouseButton(int button, int action, double x, double y)
	{
		switch (button) {
		case GLFW_MOUSE_BUTTON_RIGHT :
			switch (action) {
			case GLFW_PRESS:
				rightDragging = true;
				lastMouseX = x; 
				lastMouseY = y;
				break;
			case GLFW_RELEASE:
				rightDragging = false;
				break;
			}
			break;

		case GLFW_MOUSE_BUTTON_LEFT:
			switch (action) {
			case GLFW_PRESS:
				totalDragDist = 0;
				break;
			case GLFW_RELEASE:
				if (totalDragDist < 3.0) {
					// todo: pick
					selector->SetMode(Selector::Mode::Vertex);
					int w, h;
					glfwGetFramebufferSize(window, &w, &h);
					glm::vec4 viewport(0.f, 0.f, (float)w, (float)h);

					float flippedY = (float)h - (float)y;

					glm::vec3 nearPt = glm::unProject(glm::vec3(x, flippedY, 0.f),
						lastView, lastProj, viewport);
					glm::vec3 farPt = glm::unProject(glm::vec3(x, flippedY, 1.f),
						lastView, lastProj, viewport);
					glm::vec3 rayDir = glm::normalize(farPt - nearPt);

					selector->Pick(nearPt, rayDir);
				}
				break;
			}
			break;
		}
	}

	void MainScene::OnMouseMove(double x, double y)
	{
		float dx = x - lastMouseX, dy = y - lastMouseY;
		lastMouseX = x; lastMouseY = y;
		if (rightDragging) {
			azimuth -= dx * orbitSensitivity;
			elevation += dy * orbitSensitivity;
			elevation = glm::clamp(elevation, -89.0f, 89.0f);
		}

		totalDragDist += abs(dx) + abs(dy);
	}

	void MainScene::OnScroll(double scrollY)
	{
		distance = distance * (1 - scrollY * 0.1);
		distance = glm::clamp(distance, 0.13f, 100.f);
	}

	void MainScene::SetWindow(GLFWwindow* window)
	{
		this->window = window;
	}

	auto MainScene::LoadScene() -> bool
	{
		camera = new Camera();
		// Camera matrix
		camera->LookAt(
			glm::vec3(0, 0, 1),   // Camera position in World Space
			glm::vec3(0, 0, 0),   // and looks at the origin
			glm::vec3(0, 1, 0)    // Head is up (set to 0,1,0 to look upside-down)
		);

		glEnable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glEnable(GL_MULTISAMPLE);
		glEnable(GL_PROGRAM_POINT_SIZE);
		glEnable(GL_POINT_SPRITE);
		glTexEnvi(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_TRUE);
		glDepthMask(GL_TRUE);
		glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);

		mesh = new TriMesh();
		mesh->LoadFromFile("./res/models/xyzrgb_dragon_100k.obj");
		
		selector = new Selector();
		selector->Initialize(mesh);

		return true;
	}
}
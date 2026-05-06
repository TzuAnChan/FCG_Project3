
#include "MainScene.h"

#include <../vendor/tinyfiledialogs.h>
#define STB_IMAGE_IMPLEMENTATION
#include <../vendor/stb_image.h>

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
		if (cameraMode == CameraMode::FirstPerson) {
			float yRad = glm::radians(fpYaw), pRad = glm::radians(fpPitch);
			glm::vec3 forward = {
				glm::cos(pRad) * glm::sin(yRad),
				glm::sin(pRad),
				-glm::cos(pRad) * glm::cos(yRad)
			};
			glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0,1,0)));
			float move = fpSpeed * (float)dt;
			if (keyW) fpEye += forward            * move;
			if (keyS) fpEye -= forward            * move;
			if (keyA) fpEye -= right              * move;
			if (keyD) fpEye += right              * move;
			if (keyQ) fpEye -= glm::vec3(0,1,0)  * move;
			if (keyE) fpEye += glm::vec3(0,1,0)  * move;
		}
	}

	void MainScene::Render()
	{
		if (cameraMode == CameraMode::Orbit) {
			float azRad = glm::radians(azimuth), elRad = glm::radians(elevation);
			glm::vec3 eye = {
				distance * glm::cos(elRad) * glm::sin(azRad),
				distance * glm::sin(elRad),
				distance * glm::cos(elRad) * glm::cos(azRad)
			};
			camera->LookAt(eye, { 0,0,0 }, { 0,1,0 });
		} else {
			float yRad = glm::radians(fpYaw), pRad = glm::radians(fpPitch);
			glm::vec3 forward = {
				glm::cos(pRad) * glm::sin(yRad),
				glm::sin(pRad),
				-glm::cos(pRad) * glm::cos(yRad)
			};
			camera->LookAt(fpEye, fpEye + forward, { 0,1,0 });
		}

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
		bool pressed = (action == GLFW_PRESS || action == GLFW_REPEAT);
		switch (key) {
		case GLFW_KEY_W: keyW = pressed; break;
		case GLFW_KEY_S: keyS = pressed; break;
		case GLFW_KEY_A: keyA = pressed; break;
		case GLFW_KEY_D: keyD = pressed; break;
		case GLFW_KEY_Q: keyQ = pressed; break;
		case GLFW_KEY_E: keyE = pressed; break;
		}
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
			if (cameraMode == CameraMode::Orbit) {
				azimuth -= dx * orbitSensitivity;
				elevation += dy * orbitSensitivity;
				elevation = glm::clamp(elevation, -89.0f, 89.0f);
			} else {
				fpYaw   += dx * orbitSensitivity;
				fpPitch -= dy * orbitSensitivity;
				fpPitch = glm::clamp(fpPitch, -89.0f, 89.0f);
			}
		}

		totalDragDist += abs(dx) + abs(dy);
	}

	void MainScene::OnScroll(double scrollY)
	{
		if (cameraMode == CameraMode::Orbit) {
			distance = distance * (1.0f - (float)scrollY * 0.05f);
			distance = glm::clamp(distance, 0.01f, 100.f);
		}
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

		uvMapper = new UVMapper();

		uvPatchStore = new UVPatchStore();

		return true;
	}

	void MainScene::ConfirmUV() {
		if (pendingUV.uvs.empty()) return;
		mesh->UpdateUVBuffer(pendingUV.uvs);
		uvPatchStore->MergePatch(pendingUV.uvs);
		pendingUV = {};  // 清掉 pending
	}
	void MainScene::LoadTexture()
	{
		// Selecing texture with tinyFileDialogs
		const char* path = tinyfd_openFileDialog(
			"Selecing texture",   // 標題
			"",                   // 預設路徑
			0,                    // filter 數量
			nullptr,              // filter patterns
			nullptr,              // filter description
			0                     // 允許多選（0=否）
		);
		if (path == nullptr) return;  // 使用者取消

		// Read image with stb_image
		int width, height, channels;
		unsigned char* data = stbi_load(path, &width, &height, &channels, 0);

		// Create GL texObj
		GLuint texID;
		glGenTextures(1, &texID);
		glBindTexture(GL_TEXTURE_2D, texID);

		// Upload image data
		GLuint dataFormat;
		if (channels == 4) dataFormat = GL_RGBA;
		else dataFormat = GL_RGB;

		glTexImage2D(
			GL_TEXTURE_2D,    // 類型
			0,                // mipmap level
			dataFormat,           // GPU 內部格式
			width, height,    // 尺寸
			0,                // border（固定0）
			dataFormat,           // 來源資料格式
			GL_UNSIGNED_BYTE, // 每個 channel 的型別
			data              // stbi_load 回傳的指標
		);

		// Setting parameter
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		// Enabling texture
		mesh->BindTexture(texID);
		mesh->SetUseTexture(true);

		// Free data
		stbi_image_free(data);
	}
	void MainScene::SaveUVPatch()
	{
		// Selecing the path to save UV patch
		const char* path = tinyfd_saveFileDialog(
			"Selecing save dir",  // 標題
			"",                   // 預設路徑
			0,                    // filter 數量
			nullptr,              // filter patterns
			nullptr               // filter description
		);
		if (path == nullptr) return;  // 使用者取消

		// Save
		uvPatchStore->SavePatch(uvPatchStore->GetAllUVs(), path);
	}
	void MainScene::ClearUVs()
	{
		uvPatchStore->Clear();
		mesh->UpdateUVBuffer({});
		mesh->SetUseTexture(false);
	}
	void MainScene::LoadUVPatch()
	{
		// Selecing the path to load UV patch
		const char* path = tinyfd_openFileDialog(
			"Selecing load dir",  // 標題
			"",                   // 預設路徑
			0,                    // filter 數量
			nullptr,              // filter patterns
			nullptr,              // filter description
			0                     // 允許多選（0=否）
		);
		if (path == nullptr) return;  // 使用者取消

		// Load
		uvPatchStore->LoadAndMerge(path);
		mesh->UpdateUVBuffer(uvPatchStore->GetAllUVs());
	}
}
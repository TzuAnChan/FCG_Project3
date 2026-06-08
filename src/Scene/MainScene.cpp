
#include "MainScene.h"

#include <../vendor/tinyfiledialogs.h>
#define STB_IMAGE_IMPLEMENTATION
#include <../vendor/stb_image.h>
#include <Utilty/LoadShaders.h>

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

		mesh->Render(camera->GetProjectionMatrix(), camera->GetViewMatrix(), renderMode);

		glDepthMask(GL_FALSE);
		selector->Render(lastProj, lastView);
		glDepthMask(GL_TRUE);

		RenderRingOverlay(lastProj, lastView);

		lastView = camera->GetViewMatrix();
		lastProj = camera->GetProjectionMatrix();
	}

	void MainScene::OnResize(int width, int height)
	{
		std::cout << "MainScene Resize: " << width << " " << height << std::endl;
		if (mesh) mesh->ResizeTwoPassFBOs(width, height);
	}

	void MainScene::OnKeyboard(int key, int action)
	{
		// NOTE: no per-event logging here — GLFW fires GLFW_REPEAT continuously
		// while a movement key is held, so a flushing std::cout stalls the render
		// loop and makes WASD/QE translation lag.
		bool pressed = (action == GLFW_PRESS || action == GLFW_REPEAT);
		switch (key) {
		case GLFW_KEY_W: keyW = pressed; break;
		case GLFW_KEY_S: keyS = pressed; break;
		case GLFW_KEY_A: keyA = pressed; break;
		case GLFW_KEY_D: keyD = pressed; break;
		case GLFW_KEY_Q: keyQ = pressed; break;
		case GLFW_KEY_E: keyE = pressed; break;
		}

		// Ring tool keyboard handling — only when tool is active, only on PRESS (not REPEAT)
		if (action == GLFW_PRESS && ringTool.GetState() != EdgeRingTool::State::Idle) {
			if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
				if (ringTool.GetState() == EdgeRingTool::State::PickingSeeds) {
					if (ringTool.GetSeedVertices().size() >= 2) {
						bool ok = ringTool.ComputeRing(*mesh);
						if (ok) {
							selector->SetSelectedFaces(ringTool.GetActiveFaceSet());
						} else {
							ringComputeFailed = true;
						}
					}
					// fewer than 2 seeds: no-op
				} else if (ringTool.GetState() == EdgeRingTool::State::RingComputed) {
					selector->SetSelectedFaces(ringTool.GetActiveFaceSet());
					ringTool.Deactivate();
				}
			} else if (key == GLFW_KEY_TAB) {
				if (ringTool.GetState() == EdgeRingTool::State::RingComputed) {
					ringTool.ToggleSide();
					selector->SetSelectedFaces(ringTool.GetActiveFaceSet());
				}
			} else if (key == GLFW_KEY_ESCAPE) {
				ringTool.Clear();
				ringTool.Deactivate();
				selector->ClearMultiSelect();
			}
		}
	}

	void MainScene::ActivateRingTool()
	{
		selector->SetMode(Selector::Mode::MultiSelect);
		selector->ClearMultiSelect();
		ringTool.Activate();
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

					if (ringTool.GetState() == EdgeRingTool::State::PickingSeeds) {
						int vi = selector->PickVertexOnRay(nearPt, rayDir);
						if (vi >= 0) ringTool.AddSeedVertex(vi);
					} else {
						selector->Pick(nearPt, rayDir);
					}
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
		mesh->LoadFromFile("./res/models/Armadillo.obj");

		{
			int w = 0, h = 0;
			glfwGetFramebufferSize(window, &w, &h);
			mesh->CreateTwoPassFBOs(w, h);
		}

		selector = new Selector();
		selector->Initialize(mesh);

		InitRingRenderResources();

		uvMapper = new UVMapper();

		uvPatchStore = new UVPatchStore();

		return true;
	}

	void MainScene::InitRingRenderResources()
	{
		ShaderInfo ShaderLine[] = {
			{GL_VERTEX_SHADER,   "./res/shaders/ring_line.vp"},
			{GL_FRAGMENT_SHADER, "./res/shaders/ring_line.fp"},
			{GL_NONE, NULL}
		};
		ringLineProgram = LoadShaders(ShaderLine);

		ShaderInfo ShaderPoint[] = {
			{GL_VERTEX_SHADER,   "./res/shaders/ring_point.vp"},
			{GL_FRAGMENT_SHADER, "./res/shaders/ring_point.fp"},
			{GL_NONE, NULL}
		};
		ringPointProgram = LoadShaders(ShaderPoint);

		glGenVertexArrays(1, &seedVAO);
		glGenBuffers(1, &seedVBO);
		glGenVertexArrays(1, &ringVAO);
		glGenBuffers(1, &ringVBO);
	}

	void MainScene::RenderRingOverlay(const glm::mat4& proj, const glm::mat4& view)
	{
		if (ringTool.GetState() == EdgeRingTool::State::Idle)
			return;

		glm::mat4 model = glm::mat4(1.0f);

		// Build seed point positions
		const std::vector<int>& seedIndices = ringTool.GetSeedVertices();
		std::vector<glm::vec3> seedPositions;
		seedPositions.reserve(seedIndices.size());
		for (int idx : seedIndices) {
			auto p = mesh->point(mesh->vertex_handle(idx));
			seedPositions.push_back(glm::vec3(p[0], p[1], p[2]));
		}

		// Build ring edge endpoint positions
		const std::vector<std::pair<int, int>>& edges = ringTool.GetRingEdges();
		std::vector<glm::vec3> edgePositions;
		edgePositions.reserve(edges.size() * 2);
		for (int i = 0; i < (int)edges.size(); ++i) {
			auto pa = mesh->point(mesh->vertex_handle(edges[i].first));
			auto pb = mesh->point(mesh->vertex_handle(edges[i].second));
			edgePositions.push_back(glm::vec3(pa[0], pa[1], pa[2]));
			edgePositions.push_back(glm::vec3(pb[0], pb[1], pb[2]));
		}

		glDisable(GL_DEPTH_TEST);

		// Draw ring edges (yellow lines)
		if (!edgePositions.empty()) {
			glm::vec4 yellow(1.0f, 1.0f, 0.0f, 1.0f);

			glBindVertexArray(ringVAO);
			glBindBuffer(GL_ARRAY_BUFFER, ringVBO);
			glBufferData(GL_ARRAY_BUFFER,
				(GLsizeiptr)(edgePositions.size() * sizeof(glm::vec3)),
				edgePositions.data(),
				GL_DYNAMIC_DRAW);
			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
			glEnableVertexAttribArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, 0);

			glUseProgram(ringLineProgram);
			glUniformMatrix4fv(glGetUniformLocation(ringLineProgram, "Proj"),  1, GL_FALSE, &proj[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(ringLineProgram, "View"),  1, GL_FALSE, &view[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(ringLineProgram, "Model"), 1, GL_FALSE, &model[0][0]);
			glUniform4fv(glGetUniformLocation(ringLineProgram, "highlightColor"), 1, &yellow[0]);
			glLineWidth(2.0f);
			glDrawArrays(GL_LINES, 0, (GLsizei)edgePositions.size());
			glBindVertexArray(0);
		}

		// Draw seed vertices (cyan points) — drawn after lines so points sit on top
		if (!seedPositions.empty()) {
			glm::vec4 cyan(0.0f, 1.0f, 1.0f, 1.0f);

			glBindVertexArray(seedVAO);
			glBindBuffer(GL_ARRAY_BUFFER, seedVBO);
			glBufferData(GL_ARRAY_BUFFER,
				(GLsizeiptr)(seedPositions.size() * sizeof(glm::vec3)),
				seedPositions.data(),
				GL_DYNAMIC_DRAW);
			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
			glEnableVertexAttribArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, 0);

			glUseProgram(ringPointProgram);
			glUniformMatrix4fv(glGetUniformLocation(ringPointProgram, "Proj"),  1, GL_FALSE, &proj[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(ringPointProgram, "View"),  1, GL_FALSE, &view[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(ringPointProgram, "Model"), 1, GL_FALSE, &model[0][0]);
			glUniform4fv(glGetUniformLocation(ringPointProgram, "highlightColor"), 1, &cyan[0]);
			glDrawArrays(GL_POINTS, 0, (GLsizei)seedPositions.size());
			glBindVertexArray(0);
		}

		glEnable(GL_DEPTH_TEST);
		glUseProgram(0);
	}

	void MainScene::LoadModel() {
		const char* path = tinyfd_openFileDialog("Select Model", "", 0, nullptr, nullptr, 0);
		if (path == nullptr) return;
		delete mesh;
		mesh = new TriMesh();
		mesh->LoadFromFile(path);

		{
			int w = 0, h = 0;
			glfwGetFramebufferSize(window, &w, &h);
			mesh->CreateTwoPassFBOs(w, h);
		}

		std::cout << "Loaded faces: " << mesh->n_faces() << std::endl;
		selector->Initialize(mesh);
		ringTool.Clear();  // drop seed/ring indices from the previous mesh (avoid OOB on new mesh)
		frozenLayerInfos.clear();
		pendingUV = {};
		pendingSourceIndex = -1;
		currentTexturePath = "";
	}

	UVEditInfo MainScene::ReEditLayer(int i) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return UVEditInfo{};

		const auto& layer = frozenLayerInfos[i];
		// Load pre-transform base UVs if available, otherwise fall back to final UVs (legacy layer)
		pendingUV.uvs   = layer.baseUVs.empty() ? layer.uvs : layer.baseUVs;
		pendingUV.valid = true;
		mesh->UpdateUVBuffer(pendingUV.uvs, layer.faceSet);

		GLuint prevID = mesh->GetTexID();
		if (prevID != 0) { glDeleteTextures(1, &prevID); mesh->BindTexture(0); }

		const std::string& texPath = frozenLayerInfos[i].texturePath;
		if (!texPath.empty()) {
			int w, h, ch;
			unsigned char* data = stbi_load(texPath.c_str(), &w, &h, &ch, 4);
			if (data) {
				GLuint texID;
				glGenTextures(1, &texID);
				glBindTexture(GL_TEXTURE_2D, texID);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				stbi_image_free(data);
				mesh->BindTexture(texID);
				mesh->SetUseTexture(true);
			}
		}
		currentTexturePath = texPath;

		selector->SetMode(Selector::Mode::MultiSelect);
		selector->SetSelectedFaces(frozenLayerInfos[i].faceSet);

		mesh->SetFrozenLayerVisible(i, false);
		pendingSourceIndex = i;

		UVEditInfo info;
		info.baseUVs      = pendingUV.uvs;  // same as what we loaded
		info.rotationDeg  = layer.uvRotationDeg;
		info.translation  = layer.uvTranslation;
		info.scale        = layer.uvScale;
		info.uvRepeat     = layer.uvRepeat;
		info.flipH        = layer.uvFlipH;
		info.flipV        = layer.uvFlipV;
		mesh->SetPendingRepeat(layer.uvRepeat);
		return info;
	}

	void MainScene::UpdateFrozenLayer(int i, const UVEditInfo& info) {
		if (i < 0 || i >= (int)frozenLayerInfos.size()) return;

		frozenLayerInfos[i].uvs            = pendingUV.uvs;
		frozenLayerInfos[i].baseUVs        = info.baseUVs;
		frozenLayerInfos[i].uvRotationDeg  = info.rotationDeg;
		frozenLayerInfos[i].uvTranslation  = info.translation;
		frozenLayerInfos[i].uvScale        = info.scale;
		frozenLayerInfos[i].uvRepeat       = info.uvRepeat;
		frozenLayerInfos[i].uvFlipH        = info.flipH;
		frozenLayerInfos[i].uvFlipV        = info.flipV;
		frozenLayerInfos[i].texturePath    = currentTexturePath;
		frozenLayerInfos[i].faceSet        = selector->GetSelectedFaces();

		GLuint texID = mesh->GetTexID();
		mesh->UpdateFrozenLayer(i, pendingUV.uvs, texID, frozenLayerInfos[i].faceSet, info.uvRepeat);

		mesh->BindTexture(0);
		mesh->UpdateUVBuffer({});
		mesh->SetUseTexture(false);
		pendingUV          = {};
		currentTexturePath = "";
		pendingSourceIndex = -1;
		selector->ClearMultiSelect();
	}

	void MainScene::MoveFrozenLayer(int from, int to) {
		if (from == to) return;
		if (from < 0 || from >= (int)frozenLayerInfos.size()) return;
		if (to   < 0 || to   >= (int)frozenLayerInfos.size()) return;
		UVPatchStore::LayerData tmp = frozenLayerInfos[from];
		frozenLayerInfos.erase(frozenLayerInfos.begin() + from);
		frozenLayerInfos.insert(frozenLayerInfos.begin() + to, tmp);
		mesh->MoveFrozenLayer(from, to);
	}

	void MainScene::SetFrozenLayerVisible(int index, bool visible) {
		mesh->SetFrozenLayerVisible(index, visible);
	}

	void MainScene::SetFrozenLayerOpacity(int index, float opacity) {
		if (index < 0 || index >= (int)frozenLayerInfos.size()) return;
		frozenLayerInfos[index].opacity = opacity;
		mesh->SetFrozenLayerOpacity(index, opacity);
	}

	void MainScene::SetFrozenLayerTint(int index, bool enabled, glm::vec3 color) {
		if (index < 0 || index >= (int)frozenLayerInfos.size()) return;
		frozenLayerInfos[index].tintEnabled = enabled;
		frozenLayerInfos[index].baseColor   = color;
		mesh->SetFrozenLayerTint(index, enabled, color);
	}

	void MainScene::ConfirmUV(const UVEditInfo& info) {
		if (pendingUV.uvs.empty()) return;
		UVPatchStore::LayerData data;
		data.uvs            = pendingUV.uvs;
		data.baseUVs        = info.baseUVs;
		data.uvRotationDeg  = info.rotationDeg;
		data.uvTranslation  = info.translation;
		data.uvScale        = info.scale;
		data.uvRepeat       = info.uvRepeat;
		data.uvFlipH        = info.flipH;
		data.uvFlipV        = info.flipV;
		data.texturePath    = currentTexturePath;
		data.faceSet        = selector->GetSelectedFaces();
		data.opacity        = 1.0f;
		frozenLayerInfos.push_back(data);
		mesh->AddFrozenLayer(pendingUV.uvs, mesh->GetTexID(), data.faceSet, data.uvRepeat);
		mesh->BindTexture(0);
		mesh->UpdateUVBuffer({});
		mesh->SetUseTexture(false);
		pendingUV          = {};
		currentTexturePath = "";
		pendingSourceIndex = -1;
		selector->ClearMultiSelect();
	}

	void MainScene::DiscardPendingUV()
	{
		if (pendingSourceIndex >= 0) {
			mesh->SetFrozenLayerVisible(pendingSourceIndex, true);
			pendingSourceIndex = -1;
		}
		pendingUV = {};
		mesh->UpdateUVBuffer({});
		GLuint id = mesh->GetTexID();
		if (id != 0) {
			glDeleteTextures(1, &id);
			mesh->BindTexture(0);
		}
		mesh->SetUseTexture(false);
		currentTexturePath = "";
	}

	void MainScene::RemoveFrozenLayer(int index) {
		if (index < 0 || index >= (int)frozenLayerInfos.size()) return;
		frozenLayerInfos.erase(frozenLayerInfos.begin() + index);
		mesh->RemoveFrozenLayer(index);
	}

	GLuint MainScene::LoadTexture()
	{
		const char* path = tinyfd_openFileDialog(
			"Select Texture", "", 0, nullptr, nullptr, 0);
		if (path == nullptr) return 0;

		int width, height, channels;
		unsigned char* data = stbi_load(path, &width, &height, &channels, 4);  // force RGBA
		if (!data) return 0;

		// Delete previous pending texture if any
		GLuint prevID = mesh->GetTexID();
		if (prevID != 0) {
			glDeleteTextures(1, &prevID);
			mesh->BindTexture(0);
		}

		GLuint texID;
		glGenTextures(1, &texID);
		glBindTexture(GL_TEXTURE_2D, texID);

		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		mesh->BindTexture(texID);
		mesh->SetUseTexture(true);
		currentTexturePath = path;
		stbi_image_free(data);
		return texID;
	}

	void MainScene::SaveUVPatch()
	{
		const char* path = tinyfd_saveFileDialog(
			"Save UV Patch",
			"",
			0,
			nullptr,
			nullptr
		);
		if (path == nullptr) return;

		uvPatchStore->SaveLayers(frozenLayerInfos, path);
	}

	void MainScene::ClearUVs()
	{
		frozenLayerInfos.clear();
		mesh->UpdateUVBuffer({});
		mesh->SetUseTexture(false);
		mesh->ClearFrozenLayers();
	}

	void MainScene::LoadUVPatch()
	{
		const char* path = tinyfd_openFileDialog(
			"Load UV Patch",
			"",
			0,
			nullptr,
			nullptr,
			0
		);
		if (path == nullptr) return;

		auto layers = uvPatchStore->LoadLayers(path);
		for (auto& layer : layers) {
			GLuint texID = 0;
			if (!layer.texturePath.empty()) {
				int width, height, channels;
				// Force RGBA (4 channels) like LoadTexture/ReEditLayer. Loading native
				// channels and uploading GL_RGB crashes on strict drivers when width is
				// not a multiple of 4 (GL_UNPACK_ALIGNMENT default 4 → row over-read).
				unsigned char* data = stbi_load(layer.texturePath.c_str(), &width, &height, &channels, 4);
				if (data) {
					glGenTextures(1, &texID);
					glBindTexture(GL_TEXTURE_2D, texID);
					glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
					stbi_image_free(data);
				}
			}
			frozenLayerInfos.push_back(layer);
			mesh->AddFrozenLayer(layer.uvs, texID, layer.faceSet, layer.uvRepeat);
			mesh->SetFrozenLayerOpacity(mesh->GetFrozenLayerCount() - 1, layer.opacity);
			mesh->SetFrozenLayerTint(mesh->GetFrozenLayerCount() - 1, layer.tintEnabled, layer.baseColor);
		}
	}


	void MainScene::MoveUVVertex(int vertIdx, glm::vec2 newUV)
	{
		pendingUV.uvs[vertIdx] = newUV;
		mesh->UpdateUVBuffer(pendingUV.uvs, selector->GetSelectedFaces());
	}

	// Batch variant: apply many vertex moves with a single UV-buffer rebuild.
	// ApplyUVTransform moves every patch vertex at once; doing one rebuild here
	// instead of one per vertex turns O(N * meshFaces) into O(meshFaces).
	void MainScene::MoveUVVertices(const std::unordered_map<int, glm::vec2>& newUVs)
	{
		for (const auto& kv : newUVs)
			pendingUV.uvs[kv.first] = kv.second;
		mesh->UpdateUVBuffer(pendingUV.uvs, selector->GetSelectedFaces());
	}

	void MainScene::ResolveInteriorWithCurrentBoundary(UVMapper::Weight w)
	{
		auto& faces = selector->GetSelectedFaces();
		if (!pendingUV.valid || faces.empty()) return;
		pendingUV = uvMapper->ResolveInterior(mesh, faces, pendingUV.uvs, w);
		mesh->UpdateUVBuffer(pendingUV.uvs, faces);
		mesh->SetUseTexture(mesh->GetTexID() != 0);
	}
}

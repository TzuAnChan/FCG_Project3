#pragma once

#include <array>
#include <string>
#include <map>
#include <unordered_map>
#include <vector>

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <Component/Camera.h>
#include <Component/TriMesh.h>
#include <Component/Selector.h>
#include <Component/UVMapper.h>
#include <Component/UVPatchStore.h>
#include <Component/EdgeRingTool.h>

constexpr auto PARTSNUM = 18;

namespace CG
{
	struct UVEditInfo {
		std::unordered_map<int, glm::vec2> baseUVs;
		float     rotationDeg = 0.0f;
		glm::vec2 translation = {0.0f, 0.0f};
		float     scale       = 1.0f;
		glm::vec2 uvRepeat    = {1.0f, 1.0f};
		bool      flipH       = false;
		bool      flipV       = false;
	};

	class MainScene
	{
	public:
		enum class CameraMode { Orbit, FirstPerson };

	public:
		MainScene();
		~MainScene();

		auto Initialize() -> bool;
		void Update(double dt);
		void Render();

		void OnResize(int width, int height);
		void OnKeyboard(int key, int action);

		void OnMouseButton(int button, int action, double x, double y);
		void OnMouseMove(double x, double y);
		void OnScroll(double scrollY);

		void SetWindow(GLFWwindow* window);
		Selector* GetSelector() const { return selector; }
		CameraMode GetCameraMode() const { return cameraMode; }
		void ActivateRingTool();
		EdgeRingTool::State GetRingToolState() const { return ringTool.GetState(); }
		const EdgeRingTool& GetRingTool() const { return ringTool; }
		bool ConsumeRingError() { bool e = ringComputeFailed; ringComputeFailed = false; return e; }
		void SetCameraMode(CameraMode m) { cameraMode = m; }
		RenderMode GetRenderMode() const { return renderMode; }
		void SetRenderMode(RenderMode m) { renderMode = m; }
		bool GetShowWireframe() const { return mesh->GetShowWireframe(); }
		void SetShowWireframe(bool b) { mesh->SetShowWireframe(b); }

		void Parameterize(UVMapper::Weight w) {
			auto& faces = selector->GetSelectedFaces();
			if (faces.empty()) return;
			if (pendingUV.valid)
				pendingUV = uvMapper->ResolveInterior(mesh, faces, pendingUV.uvs, w);
			else
				pendingUV = uvMapper->Compute(mesh, faces, w);
			mesh->UpdateUVBuffer(pendingUV.uvs, faces);
			mesh->SetUseTexture(mesh->GetTexID() != 0);
		}
		UVMapper::Result& GetPendingUV() { return pendingUV; }

		TriMesh* GetMesh() const { return mesh; }

		const std::vector<UVPatchStore::LayerData>& GetFrozenLayers() const { return frozenLayerInfos; }
		void RemoveFrozenLayer(int index);

		void LoadModel();
		void ConfirmUV(const UVEditInfo& info);
		GLuint LoadTexture();
		void   DiscardPendingUV();
		const std::string& GetCurrentTexturePath() const { return currentTexturePath; }
		void SaveUVPatch();
		void LoadUVPatch();
		void ClearUVs();
		UVEditInfo ReEditLayer(int i);
		void UpdateFrozenLayer(int i, const UVEditInfo& info);
		void MoveFrozenLayer(int from, int to);
		void SetFrozenLayerVisible(int index, bool visible);
		void SetFrozenLayerOpacity(int index, float opacity);
		void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);
		int  GetPendingSourceIndex() const { return pendingSourceIndex; }
		void MoveUVVertex(int vertIdx, glm::vec2 newUV);
		void MoveUVVertices(const std::unordered_map<int, glm::vec2>& newUVs);
		void ResolveInteriorWithCurrentBoundary(UVMapper::Weight w);

	private:
		auto LoadScene() -> bool;
		void InitRingRenderResources();
		void RenderRingOverlay(const glm::mat4& proj, const glm::mat4& view);

	private:
		Camera* camera;
		TriMesh* mesh;

	private:
		// Orbit camera state
		float azimuth = 45.0f;
		float elevation = 20.0f;
		float distance = 1.0f;

		// Cached matrices for ray casting
		glm::mat4 lastView = glm::mat4(1.0f);
		glm::mat4 lastProj = glm::mat4(1.0f);

		// Orbit camera controlling helper
		bool   rightDragging = false;
		double lastMouseX = 0.0;
		double lastMouseY = 0.0;
		double totalDragDist = 0.0;
		float  orbitSensitivity = 0.3f;

		Selector* selector;
		GLFWwindow* window;

		CameraMode cameraMode = CameraMode::FirstPerson;

		// First-person state
		glm::vec3 fpEye      = glm::vec3(0.0f, 0.0f, 1.0f);
		float     fpYaw      = 0.0f;
		float     fpPitch    = 0.0f;
		float     fpSpeed    = 0.25f;
		bool      keyW = false, keyS = false, keyA = false, keyD = false,
		          keyQ = false, keyE = false;

		EdgeRingTool ringTool;
		bool ringComputeFailed = false;

		// Ring overlay render resources
		GLuint ringLineProgram = 0;
		GLuint ringPointProgram = 0;
		GLuint seedVAO = 0, seedVBO = 0;
		GLuint ringVAO = 0, ringVBO = 0;

		UVMapper* uvMapper = nullptr;
		UVMapper::Result pendingUV;

		UVPatchStore* uvPatchStore = nullptr;
		std::string currentTexturePath;
		std::vector<UVPatchStore::LayerData> frozenLayerInfos;
		RenderMode renderMode = RenderMode::Opaque;
		int pendingSourceIndex = -1;  // -1 = new layer, >= 0 = re-editing from layer i
	};
}

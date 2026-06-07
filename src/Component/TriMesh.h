#pragma once

#include <OpenMesh/Core/Mesh/TriMesh_ArrayKernelT.hh>
#include <GL/glew.h>
#include <glm/gtc/type_ptr.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace CG
{
	enum class RenderMode { Opaque, Blend, TwoPassBlend, PerLayerOpacity };

	/* Define custom traits */
	struct MyTraits : OpenMesh::DefaultTraits
	{
		// Define vertex and normal as double
		using Point = OpenMesh::Vec3d;
		using Normal = OpenMesh::Vec3d;

		// Add normal property to vertices and faces
		VertexAttributes(OpenMesh::Attributes::Normal);
		FaceAttributes(OpenMesh::Attributes::Normal);
	};

	class TriMesh : public OpenMesh::TriMesh_ArrayKernelT<MyTraits>
	{
	public:
		TriMesh();
		~TriMesh();

		bool LoadFromFile(std::string filename);

		void Render(const glm::mat4 proj, const glm::mat4 view, RenderMode mode);

		void UpdateUVBuffer(const std::unordered_map<int, glm::vec2>& uvMap,
		                    const std::unordered_set<int>& faceSet = {});
		void BindTexture(GLuint texID);
		void SetUseTexture(bool use);
		void SetPendingRepeat(glm::vec2 r);
		GLuint GetTexID() const { return uvTexID; }
		bool GetUseTexture() const { return useTexture; }

		void AddFrozenLayer(const std::unordered_map<int, glm::vec2>& uvMap, GLuint texID,
		                    const std::unordered_set<int>& faceSet = {},
		                    glm::vec2 repeat = { 1.0f, 1.0f });
		void RemoveFrozenLayer(int index);
		void ClearFrozenLayers();
		int  GetFrozenLayerCount() const { return (int)frozenLayers.size(); }

		void SetFrozenLayerVisible(int index, bool visible);
		void SetFrozenLayerOpacity(int index, float opacity);
		void SetFrozenLayerTint(int index, bool enabled, glm::vec3 color);
		void SetShowWireframe(bool b) { showWireframe = b; }
		bool GetShowWireframe() const { return showWireframe; }
		void MoveFrozenLayer(int from, int to);
		void UpdateFrozenLayer(int index,
		                       const std::unordered_map<int, glm::vec2>& uvMap,
		                       GLuint texID,
		                       const std::unordered_set<int>& faceSet = {},
		                       glm::vec2 repeat = { 1.0f, 1.0f });

		void CreateTwoPassFBOs(int w, int h);
		void ResizeTwoPassFBOs(int w, int h);

	private:
		void CreateBuffers();

		// halfedge, face, and vertex normals
		OpenMesh::Vec3d normal(const HalfedgeHandle he) const;
		OpenMesh::Vec3d normal(const EdgeHandle e) const;
		OpenMesh::Vec3d normal(const FaceHandle f) const;
		OpenMesh::Vec3d normal(const VertexHandle v) const;

		glm::vec3 d2f(OpenMesh::Vec3d v);

	private:
		struct FrozenLayer {
			GLuint vao;
			GLuint uvVBO;
			GLuint texID;
			bool   visible = true;
			float  opacity = 1.0f;
			glm::vec2 uvRepeat = { 1.0f, 1.0f };
			bool      tintEnabled = false;
			glm::vec3 baseColor   = { 1.0f, 1.0f, 1.0f };
		};

		/* Buffers for solid rendering */
		GLuint sVAO;
		GLuint sVBOp;
		GLuint sVBOn;
		GLuint sVBOuv;
		GLuint sUBO;

		/* Buffers for wireframe rendering */
		GLuint wVAO;
		GLuint wVBOp;
		GLuint wVBOn;
		GLuint wUBO;

		/* Phong shader */
		GLuint programPhong;
		GLuint pMatVPID;
		GLuint pModelID;
		GLuint pMatKaID;
		GLuint pMatKdID;
		GLuint pMatKsID;

		/* UV texture shader */
		GLuint programUV;
		GLuint uvMatVPID;
		GLuint uvModelID;
		GLuint uvTexSamplerID;
		GLuint uvRepeatID = 0;
		GLuint uvTexID = 0;
		bool   useTexture = false;
		glm::vec2 pendingRepeat = { 1.0f, 1.0f };

		/* Frozen UV layers (one per confirmed/loaded patch) */
		GLuint programFrozen;
		GLuint frozenMatVPID;
		GLuint frozenModelID;
		GLuint frozenTexSamplerID;
		GLuint frozenBlendModeID;
		GLuint frozenRepeatID = 0;
		std::vector<FrozenLayer> frozenLayers;

		/* Two-Pass Blend resources */
		GLuint countFBO = 0;
		GLuint countTex = 0;   // GL_R32I — per-pixel layer count
		GLuint accumFBO = 0;
		GLuint accumTex = 0;   // GL_RGBA16F — accumulated weighted colour
		int    fboWidth  = 0;
		int    fboHeight = 0;

		GLuint programCount;
		GLuint countMatVPID;
		GLuint countModelID;

		GLuint programAccum;
		GLuint accumMatVPID;
		GLuint accumModelID;
		GLuint accumTexSamplerID;
		GLuint accumCountTexID;

		/* Per-Layer Opacity mode; Blend-based, scales each layer's alpha */
		GLuint programFrozenOpacity;
		GLuint frozenOpMatVPID;
		GLuint frozenOpModelID;
		GLuint frozenOpTexSamplerID;
		GLuint frozenOpacityID;
		GLuint frozenOpRepeatID = 0;
		GLuint frozenOpTintEnabledID = 0;
		GLuint frozenOpBaseColorID   = 0;

		GLuint programComposite;
		GLuint compositeMatVPID;
		GLuint compositeModelID;
		GLuint compositeCountTexID;
		GLuint compositeAccumTexID;

		/* Line shader */
		GLuint programLine;
		GLuint lMatVPID;
		GLuint lModelID;
		GLuint lMatKdID;

		/* Model properties */
		glm::mat4 model;
		glm::vec3 colorAmbient;
		glm::vec3 colorDiffuse;
		glm::vec3 colorSpecular;
		glm::vec3 colorLine;
		bool showWireframe = true;

	};

	// ---- data structures ----
	using Point = TriMesh::Point;
	// ---- Handles ----
	using VertexHandle = TriMesh::VertexHandle;
	using HalfedgeHandle = TriMesh::HalfedgeHandle;
	using EdgeHandle = TriMesh::EdgeHandle;
	using FaceHandle = TriMesh::FaceHandle;
	// ---- Iterators ----
	using EdgeIter = TriMesh::EdgeIter;
	using VertexIter = TriMesh::VertexIter;
	using FaceIter = TriMesh::FaceIter;
	using VertexOHalfedgeIter = TriMesh::VertexOHalfedgeIter;
	using VertexVertexIter = TriMesh::VertexVertexIter;
}

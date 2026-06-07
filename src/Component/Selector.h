#pragma once

#include <glm/glm.hpp>
#include <GL/glew.h>
#include <Component/TriMesh.h>
#include <unordered_set>

namespace CG {
	class Selector {
	public:
		enum class Mode {Face, Vertex, MultiSelect};

		Selector();
		~Selector();
		void Initialize(const TriMesh* mesh);
		bool Pick(glm::vec3 origin, glm::vec3 dir);
		void Render(const glm::mat4& proj, const glm::mat4& view);
		void SetMode(Mode m);
		Mode GetMode() const;
		FaceHandle   GetSelectedFace()   const;
		VertexHandle GetSelectedVertex() const;
		void SetFaceColor(glm::vec4 c);
		void SetVertColor(glm::vec4 c);

		const std::unordered_set<int>& GetSelectedFaces() const { return selectedFaces; }
		void ClearMultiSelect() { selectedFaces.clear(); RebuildHighlightBuffers(); }
		void SetSelectedFaces(const std::unordered_set<int>& faces);
		int PickVertexOnRay(glm::vec3 origin, glm::vec3 dir) const;

	private:
		bool MollerTrumbore(
			glm::vec3 rayOrigin, glm::vec3 rayDir,
			glm::vec3 v0, glm::vec3 v1, glm::vec3 v2,
			float& t, float& baryU, float& baryV) const;
		void RebuildHighlightBuffers();
		bool IsFaceSetConnected(const std::unordered_set<int>& faces) const;
		bool IsAdjacentToSelection(int faceIdx) const;

	private:
		const TriMesh* mesh;
		Mode mode;
		FaceHandle selectedFace;
		VertexHandle selectedVertex;
		std::unordered_set<int> selectedFaces;
		int multiSelectLineCount = 0;
		GLuint faceVAO = 0;
		GLuint faceVBO = 0;
		GLuint vertVAO = 0;
		GLuint vertVBO = 0;
		GLuint lineProgram = 0;
		GLuint pointProgram = 0;
		glm::vec4 faceColor = glm::vec4(1.0f, 0.6f, 0.0f, 1.0f);
		glm::vec4 vertColor = glm::vec4(0.2f, 1.0f, 0.8f, 1.0f);
	};
}

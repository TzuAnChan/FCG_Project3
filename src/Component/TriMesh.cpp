#include <OpenMesh/Core/IO/MeshIO.hh>

#include "TriMesh.h"
#include <Utilty/LoadShaders.h>

namespace CG
{
	TriMesh::TriMesh()
	{
		model = glm::mat4(1.0);

		colorAmbient = glm::vec3(0.2, 0.2, 0.2);
		colorDiffuse = glm::vec3(1.0, 1.0, 0.2);
		colorSpecular = glm::vec3(1.0, 1.0, 1.0);
		colorLine = glm::vec3(0.8, 0.8, 0.8);
	}

	TriMesh::~TriMesh()
	{

	}

	bool TriMesh::LoadFromFile(std::string filename)
	{
		OpenMesh::IO::Options opt = OpenMesh::IO::Options::VertexNormal;
		bool isRead = OpenMesh::IO::read_mesh(*this, filename, opt);

		if (isRead)
		{
			// If the file did not provide vertex normals and mesh has vertex normal, then calculate them
			if (!opt.check(OpenMesh::IO::Options::VertexNormal) && this->has_vertex_normals())
			{
				this->update_normals();
			}

			CreateBuffers();
		}

		return isRead;
	}

	void TriMesh::Render(const glm::mat4 proj, const glm::mat4 view, RenderMode mode)
	{
#pragma region Solid Rendering
		glUseProgram(programPhong);
		glBindVertexArray(sVAO);

		glUniformMatrix4fv(pModelID, 1, GL_FALSE, &model[0][0]);
		glUniform3fv(pMatKaID, 1, &colorAmbient[0]);
		glUniform3fv(pMatKdID, 1, &colorDiffuse[0]);
		glUniform3fv(pMatKsID, 1, &colorSpecular[0]);

		// update data to UBO for MVP
		glBindBuffer(GL_UNIFORM_BUFFER, sUBO);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
		glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
		glBindBuffer(GL_UNIFORM_BUFFER, 0);

		// Draw solid mesh
		glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);

		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(-1.0f, -1.0f);

		// Draw frozen layers (index 0 first, n-1 last → highest index on top)
		{
			bool blend = (mode == RenderMode::Blend);
			if (blend) {
				glEnable(GL_BLEND);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			}
			glDepthFunc(GL_LEQUAL);
			glUseProgram(programFrozen);
			glUniformMatrix4fv(frozenModelID, 1, GL_FALSE, &model[0][0]);
			glUniform1i(frozenBlendModeID, blend ? 1 : 0);
			for (auto& layer : frozenLayers) {
				if (!layer.visible) continue;
				glBindVertexArray(layer.vao);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, layer.texID);
				glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
			}
			if (blend) glDisable(GL_BLEND);
			glDepthFunc(GL_LESS);
		}

		// Draw current editing texture layer (more negative offset → always above frozen layers)
		glPolygonOffset(-2.0f, -2.0f);
		if (useTexture && uvTexID != 0) {
			glUseProgram(programUV);
			glBindVertexArray(sVAO);
			glUniformMatrix4fv(uvModelID, 1, GL_FALSE, &model[0][0]);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, uvTexID);
			glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
		}

		glDisable(GL_POLYGON_OFFSET_FILL);
#pragma endregion

#pragma region Wireframe Rendering
		glUseProgram(programLine);
		glBindVertexArray(wVAO);

		glUniformMatrix4fv(lModelID, 1, GL_FALSE, &model[0][0]);
		glUniform3fv(lMatKdID, 1, &colorLine[0]);

		// update data to UBO for MVP
		glBindBuffer(GL_UNIFORM_BUFFER, wUBO);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
		glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
		glBindBuffer(GL_UNIFORM_BUFFER, 0);

		glLineWidth(1.5f);
		// Draw wireframe mesh
		glDrawArrays(GL_LINES, 0, this->n_edges() * 2);
#pragma endregion

		// Unbind shader and VAO
		glBindVertexArray(0);
		glUseProgram(0);
	}

	void TriMesh::UpdateUVBuffer(const std::unordered_map<int, glm::vec2>& uvMap,
	                             const std::unordered_set<int>& faceSet)
	{
		std::vector<glm::vec2> face_uvs;
		glm::vec2 fallback = { -1.0f, -1.0f };
		for (FaceHandle f : this->faces())
		{
			TriMesh::ConstFaceVertexCCWIter it = this->cfv_ccwbegin(f);
			VertexHandle first = *it;
			++it;
			uint face_triangles = this->valence(f) - 2;
			for (uint j = 0; j < face_triangles; ++j)
			{
				// Face must be in faceSet (when provided) AND all vertices in uvMap.
				// Prevents boundary-vertex leakage onto adjacent unselected faces.
				bool faceOk = faceSet.empty() || faceSet.count(f.idx()) > 0;
				auto i0 = uvMap.find(first.idx());
				auto i1 = uvMap.find(it->idx());
				VertexHandle third = *(std::next(it));
				auto i2 = uvMap.find(third.idx());

				if (!faceOk || i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) {
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
				} else {
					face_uvs.push_back(i0->second);
					face_uvs.push_back(i1->second);
					face_uvs.push_back(i2->second);
				}
				++it;
			}
		}

		glBindBuffer(GL_ARRAY_BUFFER, sVBOuv);
		glBufferSubData(GL_ARRAY_BUFFER, 0, face_uvs.size() * sizeof(glm::vec2), face_uvs.data());
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	void TriMesh::BindTexture(GLuint texID)
	{
		uvTexID = texID;
	}

	void TriMesh::SetUseTexture(bool use)
	{
		useTexture = use;
	}

	void TriMesh::AddFrozenLayer(const std::unordered_map<int, glm::vec2>& uvMap, GLuint texID,
	                             const std::unordered_set<int>& faceSet)
	{
		glm::vec2 fallback = { -1.0f, -1.0f };
		std::vector<glm::vec2> face_uvs;
		for (FaceHandle f : this->faces())
		{
			TriMesh::ConstFaceVertexCCWIter it = this->cfv_ccwbegin(f);
			VertexHandle first = *it;
			++it;
			uint face_triangles = this->valence(f) - 2;
			for (uint j = 0; j < face_triangles; ++j)
			{
				bool faceOk = faceSet.empty() || faceSet.count(f.idx()) > 0;
				auto i0 = uvMap.find(first.idx());
				auto i1 = uvMap.find(it->idx());
				VertexHandle third = *(std::next(it));
				auto i2 = uvMap.find(third.idx());
				if (!faceOk || i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) {
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
				} else {
					face_uvs.push_back(i0->second);
					face_uvs.push_back(i1->second);
					face_uvs.push_back(i2->second);
				}
				++it;
			}
		}

		FrozenLayer layer;
		layer.texID = texID;

		glGenVertexArrays(1, &layer.vao);
		glBindVertexArray(layer.vao);

		glBindBuffer(GL_ARRAY_BUFFER, sVBOp);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(0);

		glBindBuffer(GL_ARRAY_BUFFER, sVBOn);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(1);

		glGenBuffers(1, &layer.uvVBO);
		glBindBuffer(GL_ARRAY_BUFFER, layer.uvVBO);
		glBufferData(GL_ARRAY_BUFFER, face_uvs.size() * sizeof(glm::vec2), face_uvs.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(2);

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindVertexArray(0);

		frozenLayers.push_back(layer);
	}

	void TriMesh::RemoveFrozenLayer(int index)
	{
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		glDeleteVertexArrays(1, &frozenLayers[index].vao);
		glDeleteBuffers(1, &frozenLayers[index].uvVBO);
		frozenLayers.erase(frozenLayers.begin() + index);
	}

	void TriMesh::ClearFrozenLayers()
	{
		for (auto& layer : frozenLayers) {
			glDeleteVertexArrays(1, &layer.vao);
			glDeleteBuffers(1, &layer.uvVBO);
		}
		frozenLayers.clear();
	}

	void TriMesh::SetFrozenLayerVisible(int index, bool visible) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].visible = visible;
	}

	void TriMesh::MoveFrozenLayer(int from, int to) {
		if (from == to) return;
		if (from < 0 || from >= (int)frozenLayers.size()) return;
		if (to   < 0 || to   >= (int)frozenLayers.size()) return;
		FrozenLayer tmp = frozenLayers[from];
		frozenLayers.erase(frozenLayers.begin() + from);
		frozenLayers.insert(frozenLayers.begin() + to, tmp);
	}

	void TriMesh::UpdateFrozenLayer(int index,
	                                const std::unordered_map<int, glm::vec2>& uvMap,
	                                GLuint texID,
	                                const std::unordered_set<int>& faceSet)
	{
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		glm::vec2 fallback = { -1.0f, -1.0f };
		std::vector<glm::vec2> face_uvs;
		for (FaceHandle f : this->faces()) {
			TriMesh::ConstFaceVertexCCWIter it = this->cfv_ccwbegin(f);
			VertexHandle first = *it; ++it;
			uint face_triangles = this->valence(f) - 2;
			for (uint j = 0; j < face_triangles; ++j) {
				bool faceOk = faceSet.empty() || faceSet.count(f.idx()) > 0;
				auto i0 = uvMap.find(first.idx());
				auto i1 = uvMap.find(it->idx());
				VertexHandle third = *(std::next(it));
				auto i2 = uvMap.find(third.idx());
				if (!faceOk || i0 == uvMap.end() || i1 == uvMap.end() || i2 == uvMap.end()) {
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
					face_uvs.push_back(fallback);
				} else {
					face_uvs.push_back(i0->second);
					face_uvs.push_back(i1->second);
					face_uvs.push_back(i2->second);
				}
				++it;
			}
		}
		glBindBuffer(GL_ARRAY_BUFFER, frozenLayers[index].uvVBO);
		glBufferData(GL_ARRAY_BUFFER,
		             face_uvs.size() * sizeof(glm::vec2),
		             face_uvs.data(), GL_DYNAMIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);

		frozenLayers[index].texID   = texID;
		frozenLayers[index].visible = true;
	}

	void TriMesh::CreateBuffers()
	{
#pragma region Phong Shader
		ShaderInfo shadersPhong[] = {
			{ GL_VERTEX_SHADER, "./res/shaders/DSPhong_Material.vp" },//vertex shader
			{ GL_FRAGMENT_SHADER, "./res/shaders/DSPhong_Material.fp" },//fragment shader
			{ GL_NONE, NULL } };
		programPhong = LoadShaders(shadersPhong);

		glUseProgram(programPhong);

		pMatVPID = glGetUniformBlockIndex(programPhong, "MatVP");
		pModelID = glGetUniformLocation(programPhong, "Model");
		pMatKaID = glGetUniformLocation(programPhong, "Material.Ka");
		pMatKdID = glGetUniformLocation(programPhong, "Material.Kd");
		pMatKsID = glGetUniformLocation(programPhong, "Material.Ks");
#pragma endregion

#pragma region UV Texture Shader
	ShaderInfo shadersUV[] = {
		{ GL_VERTEX_SHADER,   "./res/shaders/mesh_uv.vp" },
		{ GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv.fp" },
		{ GL_NONE, NULL } };
	programUV = LoadShaders(shadersUV);

	glUseProgram(programUV);

	uvMatVPID = glGetUniformBlockIndex(programUV, "MatVP");
	uvModelID = glGetUniformLocation(programUV, "Model");
	uvTexSamplerID = glGetUniformLocation(programUV, "texSampler");
	glUniform1i(uvTexSamplerID, 0);
	glUniformBlockBinding(programUV, uvMatVPID, 0);
#pragma endregion

#pragma region Frozen UV Shader
	ShaderInfo shadersFrozen[] = {
		{ GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
		{ GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_frozen.fp" },
		{ GL_NONE, NULL } };
	programFrozen = LoadShaders(shadersFrozen);
	glUseProgram(programFrozen);
	frozenMatVPID      = glGetUniformBlockIndex(programFrozen, "MatVP");
	frozenModelID      = glGetUniformLocation(programFrozen, "Model");
	frozenTexSamplerID = glGetUniformLocation(programFrozen, "texSampler");
	glUniform1i(frozenTexSamplerID, 0);
	glUniformBlockBinding(programFrozen, frozenMatVPID, 0);
	frozenBlendModeID = glGetUniformLocation(programFrozen, "uBlendMode");
#pragma endregion
	

#pragma region Line Shader
		ShaderInfo shadersLine[] = {
			{ GL_VERTEX_SHADER, "./res/shaders/line.vp" },//vertex shader
			{ GL_FRAGMENT_SHADER, "./res/shaders/line.fp" },//fragment shader
			{ GL_NONE, NULL } };
		programLine = LoadShaders(shadersLine);

		glUseProgram(programLine);

		lMatVPID = glGetUniformBlockIndex(programLine, "MatVP");
		lModelID = glGetUniformLocation(programLine, "Model");
		lMatKdID = glGetUniformLocation(programLine, "Material.Kd");
#pragma endregion

#pragma region Solid Rendering
		glGenVertexArrays(1, &sVAO);
		glBindVertexArray(sVAO);

		// UBO
		glGenBuffers(1, &sUBO);
		glBindBuffer(GL_UNIFORM_BUFFER, sUBO);
		glBufferData(GL_UNIFORM_BUFFER, sizeof(glm::mat4) * 2, NULL, GL_DYNAMIC_DRAW);
		// get uniform struct size
		int sUBOsize = 0;
		glGetActiveUniformBlockiv(programPhong, pMatVPID, GL_UNIFORM_BLOCK_DATA_SIZE, &sUBOsize);
		// bind UBO to its idx
		glBindBufferRange(GL_UNIFORM_BUFFER, 0, sUBO, 0, sUBOsize);
		glUniformBlockBinding(programPhong, pMatVPID, 0);

		// triangle vertex index
		std::vector<glm::vec3> face_vertices;
		std::vector<glm::vec3> face_normals;
		for (FaceHandle f : this->faces())
		{
			// this is basically a triangle fan for any face valence
			TriMesh::ConstFaceVertexCCWIter it = this->cfv_ccwbegin(f);
			VertexHandle first = *it;
			++it;
			uint face_triangles = this->valence(f) - 2;
			for (uint j = 0; j < face_triangles; ++j)
			{
				face_vertices.push_back(d2f(point(first)));
				face_normals.push_back(d2f(normal(first)));

				face_vertices.push_back(d2f(point(*it)));
				face_normals.push_back(d2f(normal(*it)));
				++it;
				face_vertices.push_back(d2f(point(*it)));
				face_normals.push_back(d2f(normal(*it)));
			}
		}

		glGenBuffers(1, &sVBOp);
		glBindBuffer(GL_ARRAY_BUFFER, sVBOp);
		glBufferData(GL_ARRAY_BUFFER, face_vertices.size() * sizeof(glm::vec3), glm::value_ptr(face_vertices[0]), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(0);

		glGenBuffers(1, &sVBOn);
		glBindBuffer(GL_ARRAY_BUFFER, sVBOn);
		glBufferData(GL_ARRAY_BUFFER, face_normals.size() * sizeof(glm::vec3), glm::value_ptr(face_normals[0]), GL_STATIC_DRAW);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(1);

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindVertexArray(0);
#pragma endregion

#pragma region UV Texture Rendering
		std::vector<glm::vec2> uvInit(face_vertices.size(), glm::vec2(-1.0f));
		glBindVertexArray(sVAO);

		glGenBuffers(1, &sVBOuv);
		glBindBuffer(GL_ARRAY_BUFFER, sVBOuv);
		glBufferData(GL_ARRAY_BUFFER, uvInit.size() * sizeof(glm::vec2), uvInit.data(), GL_DYNAMIC_DRAW);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(2);

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindVertexArray(0);
#pragma endregion

#pragma region Wireframe Rendering
		glGenVertexArrays(1, &wVAO);
		glBindVertexArray(wVAO);

		// UBO
		glGenBuffers(1, &wUBO);
		glBindBuffer(GL_UNIFORM_BUFFER, wUBO);
		glBufferData(GL_UNIFORM_BUFFER, sizeof(glm::mat4) * 2, NULL, GL_DYNAMIC_DRAW);
		// get uniform struct size
		int wUBOsize = 0;
		glGetActiveUniformBlockiv(programLine, lMatVPID, GL_UNIFORM_BLOCK_DATA_SIZE, &wUBOsize);
		// bind UBO to its idx
		glBindBufferRange(GL_UNIFORM_BUFFER, 0, wUBO, 0, wUBOsize);
		glUniformBlockBinding(programLine, lMatVPID, 0);

		// triangle vertex index
		std::vector<glm::vec3> edge_vertices;
		std::vector<glm::vec3> edge_normals;
		for (EdgeHandle e : this->edges())
		{
			HalfedgeHandle he = this->halfedge_handle(e, 0);
			edge_vertices.push_back(d2f(point(from_vertex_handle(he))));
			edge_vertices.push_back(d2f(point(to_vertex_handle(he))));
			edge_normals.push_back(d2f(normal(e)));
			edge_normals.push_back(d2f(normal(e)));
		}

		glGenBuffers(1, &wVBOp);
		glBindBuffer(GL_ARRAY_BUFFER, wVBOp);
		glBufferData(GL_ARRAY_BUFFER, edge_vertices.size() * sizeof(glm::vec3), glm::value_ptr(edge_vertices[0]), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(0);

		glGenBuffers(1, &wVBOn);
		glBindBuffer(GL_ARRAY_BUFFER, wVBOn);
		glBufferData(GL_ARRAY_BUFFER, edge_normals.size() * sizeof(glm::vec3), glm::value_ptr(edge_normals[0]), GL_STATIC_DRAW);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, 0);
		glEnableVertexAttribArray(1);

		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindVertexArray(0);
#pragma endregion
	}

	OpenMesh::Vec3d TriMesh::normal(const HalfedgeHandle he) const
	{
		const FaceHandle f = face_handle(he);
		if (f.is_valid())
		{
			return normal(f);
		}
		else
		{
			return OpenMesh::Vec3d(0, 0, 0);
		}
	}

	OpenMesh::Vec3d TriMesh::normal(const EdgeHandle e) const
	{
		const HalfedgeHandle he0 = halfedge_handle(e, 0);
		const HalfedgeHandle he1 = halfedge_handle(e, 1);
		assert(!is_boundary(he0) || !is_boundary(he1)); // free edge, bad
		if (is_boundary(he0))
		{
			return normal(face_handle(he1));
		}
		else if (is_boundary(he1))
		{
			return normal(face_handle(he0));
		}
		else
		{
			return (normal(face_handle(he0)) + normal(face_handle(he1))).normalized();
		}
	}

	OpenMesh::Vec3d TriMesh::normal(const FaceHandle f) const
	{
		return OpenMesh::TriMesh_ArrayKernelT<MyTraits>::normal(f);
	}

	OpenMesh::Vec3d TriMesh::normal(const VertexHandle v) const
	{
		return OpenMesh::TriMesh_ArrayKernelT<MyTraits>::normal(v);
	}

	glm::vec3 TriMesh::d2f(OpenMesh::Vec3d v)
	{
		return glm::vec3(v[0], v[1], v[2]);
	}
}

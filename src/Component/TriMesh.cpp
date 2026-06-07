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

		// Update view/proj once per frame on the buffer actually bound to MatVP
		// binding point 0 (wUBO — bound last in CreateBuffers, so it is the live
		// buffer every program reads). Must run unconditionally before any draw;
		// otherwise hiding the wireframe would freeze all geometry on stale matrices.
		glBindBuffer(GL_UNIFORM_BUFFER, wUBO);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4), &view);
		glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4), &proj);
		glBindBuffer(GL_UNIFORM_BUFFER, 0);

		// Draw solid mesh
		glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);

		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(-1.0f, -1.0f);

		// Draw frozen layers
		{
			// Collect visible layer indices
			std::vector<int> visIdx;
			for (int i = 0; i < (int)frozenLayers.size(); ++i)
				if (frozenLayers[i].visible) visIdx.push_back(i);

			if (mode == RenderMode::TwoPassBlend && !visIdx.empty()) {
				// Note: texture repeat (uRepeat) is intentionally applied only in the Opaque/Blend and pending paths per design spec; not plumbed here.
				// ── Pass 1: Count ──────────────────────────────────────────────────
				glBindFramebuffer(GL_FRAMEBUFFER, countFBO);
				GLint zero[4] = { 0, 0, 0, 0 };
				glClearBufferiv(GL_COLOR, 0, zero);
				glDisable(GL_DEPTH_TEST);
				glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

				glUseProgram(programCount);
				glUniformMatrix4fv(countModelID, 1, GL_FALSE, &model[0][0]);
				glBindImageTexture(0, countTex, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32I);

				for (int i : visIdx) {
					glBindVertexArray(frozenLayers[i].vao);
					glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
				}

				glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
				glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

				// ── Pass 2: Accum ──────────────────────────────────────────────────
				glBindFramebuffer(GL_FRAMEBUFFER, accumFBO);
				glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
				glClear(GL_COLOR_BUFFER_BIT);

				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE);

				glUseProgram(programAccum);
				glUniformMatrix4fv(accumModelID, 1, GL_FALSE, &model[0][0]);

				glActiveTexture(GL_TEXTURE1);
				glBindTexture(GL_TEXTURE_2D, countTex);

				for (int i : visIdx) {
					glBindVertexArray(frozenLayers[i].vao);
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, frozenLayers[i].texID);
					glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
				}

				glDisable(GL_BLEND);
				glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);

				// ── Pass 3: Composite ──────────────────────────────────────────────
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
				glEnable(GL_DEPTH_TEST);
				glDepthFunc(GL_LEQUAL);

				glEnable(GL_BLEND);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

				glUseProgram(programComposite);
				glUniformMatrix4fv(compositeModelID, 1, GL_FALSE, &model[0][0]);

				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, countTex);
				glActiveTexture(GL_TEXTURE1);
				glBindTexture(GL_TEXTURE_2D, accumTex);

				glBindVertexArray(sVAO);
				glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);

				glDisable(GL_BLEND);
				glDepthFunc(GL_LESS);

				// Restore texture unit state
				glActiveTexture(GL_TEXTURE1);
				glBindTexture(GL_TEXTURE_2D, 0);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, 0);

			} else if (mode == RenderMode::PerLayerOpacity) {
				glEnable(GL_BLEND);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
				glDepthFunc(GL_LEQUAL);
				glUseProgram(programFrozenOpacity);
				glUniformMatrix4fv(frozenOpModelID, 1, GL_FALSE, &model[0][0]);
				for (auto& layer : frozenLayers) {
					if (!layer.visible) continue;
					glUniform1f(frozenOpacityID, layer.opacity);
					glUniform2f(frozenOpRepeatID, layer.uvRepeat.x, layer.uvRepeat.y);
					glUniform1i(frozenOpTintEnabledID, layer.tintEnabled ? 1 : 0);
					glUniform3f(frozenOpBaseColorID, layer.baseColor.x, layer.baseColor.y, layer.baseColor.z);
					glBindVertexArray(layer.vao);
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, layer.texID);
					glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
				}
				glDisable(GL_BLEND);
				glDepthFunc(GL_LESS);
			} else {
				// Opaque / Blend — existing behaviour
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
					glUniform2f(frozenRepeatID, layer.uvRepeat.x, layer.uvRepeat.y);
					glBindVertexArray(layer.vao);
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, layer.texID);
					glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
				}
				if (blend) glDisable(GL_BLEND);
				glDepthFunc(GL_LESS);
			}
		}

		// Draw current editing texture layer (more negative offset → always above frozen layers)
		glPolygonOffset(-2.0f, -2.0f);
		if (useTexture && uvTexID != 0) {
			glUseProgram(programUV);
			glBindVertexArray(sVAO);
			glUniformMatrix4fv(uvModelID, 1, GL_FALSE, &model[0][0]);
			glUniform2f(uvRepeatID, pendingRepeat.x, pendingRepeat.y);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, uvTexID);
			glDrawArrays(GL_TRIANGLES, 0, this->n_faces() * 3);
		}

		glDisable(GL_POLYGON_OFFSET_FILL);
#pragma endregion

#pragma region Wireframe Rendering
		if (showWireframe) {
			glUseProgram(programLine);
			glBindVertexArray(wVAO);

			glUniformMatrix4fv(lModelID, 1, GL_FALSE, &model[0][0]);
			glUniform3fv(lMatKdID, 1, &colorLine[0]);

			glLineWidth(1.5f);
			// Draw wireframe mesh
			glDrawArrays(GL_LINES, 0, this->n_edges() * 2);
		}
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

	void TriMesh::SetPendingRepeat(glm::vec2 r)
	{
		pendingRepeat = r;
	}

	void TriMesh::AddFrozenLayer(const std::unordered_map<int, glm::vec2>& uvMap, GLuint texID,
	                             const std::unordered_set<int>& faceSet, glm::vec2 repeat)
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
		layer.uvRepeat = repeat;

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

	void TriMesh::CreateTwoPassFBOs(int w, int h)
	{
		if (w <= 0 || h <= 0) return;

		// Delete old resources if they exist
		if (fboWidth != 0) {
			glDeleteFramebuffers(1, &countFBO);
			glDeleteTextures(1, &countTex);
			glDeleteFramebuffers(1, &accumFBO);
			glDeleteTextures(1, &accumTex);
		}

		// Count FBO (GL_R32I integer texture)
		glGenTextures(1, &countTex);
		glBindTexture(GL_TEXTURE_2D, countTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R32I, w, h, 0, GL_RED_INTEGER, GL_INT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glBindTexture(GL_TEXTURE_2D, 0);

		glGenFramebuffers(1, &countFBO);
		glBindFramebuffer(GL_FRAMEBUFFER, countFBO);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, countTex, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		// Accum FBO (GL_RGBA16F float texture)
		glGenTextures(1, &accumTex);
		glBindTexture(GL_TEXTURE_2D, accumTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glBindTexture(GL_TEXTURE_2D, 0);

		glGenFramebuffers(1, &accumFBO);
		glBindFramebuffer(GL_FRAMEBUFFER, accumFBO);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, accumTex, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		fboWidth  = w;
		fboHeight = h;
	}

	void TriMesh::ResizeTwoPassFBOs(int w, int h)
	{
		CreateTwoPassFBOs(w, h);
	}

	void TriMesh::SetFrozenLayerVisible(int index, bool visible) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].visible = visible;
	}

	void TriMesh::SetFrozenLayerOpacity(int index, float opacity) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].opacity = opacity;
	}

	void TriMesh::SetFrozenLayerTint(int index, bool enabled, glm::vec3 color) {
		if (index < 0 || index >= (int)frozenLayers.size()) return;
		frozenLayers[index].tintEnabled = enabled;
		frozenLayers[index].baseColor   = color;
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
	                                const std::unordered_set<int>& faceSet,
	                                glm::vec2 repeat)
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

		frozenLayers[index].texID    = texID;
		frozenLayers[index].visible  = true;
		frozenLayers[index].uvRepeat = repeat;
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
	uvRepeatID = glGetUniformLocation(programUV, "uRepeat");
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
	frozenRepeatID = glGetUniformLocation(programFrozen, "uRepeat");
#pragma endregion

#pragma region Two-Pass Blend Shaders
    // Count pass
    ShaderInfo shadersCount[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_count.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_count.fp" },
        { GL_NONE, NULL } };
    programCount = LoadShaders(shadersCount);
    glUseProgram(programCount);
    countMatVPID = glGetUniformBlockIndex(programCount, "MatVP");
    countModelID = glGetUniformLocation(programCount, "Model");
    glUniformBlockBinding(programCount, countMatVPID, 0);

    // Accum pass (shares frozen.vp)
    ShaderInfo shadersAccum[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_accum.fp" },
        { GL_NONE, NULL } };
    programAccum = LoadShaders(shadersAccum);
    glUseProgram(programAccum);
    accumMatVPID      = glGetUniformBlockIndex(programAccum, "MatVP");
    accumModelID      = glGetUniformLocation(programAccum, "Model");
    accumTexSamplerID = glGetUniformLocation(programAccum, "texSampler");
    accumCountTexID   = glGetUniformLocation(programAccum, "countTex");
    glUniform1i(accumTexSamplerID, 0);   // GL_TEXTURE0 = layer texture
    glUniform1i(accumCountTexID,   1);   // GL_TEXTURE1 = countTex
    glUniformBlockBinding(programAccum, accumMatVPID, 0);

    // Per-Layer Opacity program (Blend-based; scales each layer's alpha)
    ShaderInfo shadersFrozenOp[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_frozen_opacity.fp" },
        { GL_NONE, NULL } };
    programFrozenOpacity = LoadShaders(shadersFrozenOp);
    glUseProgram(programFrozenOpacity);
    frozenOpMatVPID      = glGetUniformBlockIndex(programFrozenOpacity, "MatVP");
    frozenOpModelID      = glGetUniformLocation(programFrozenOpacity, "Model");
    frozenOpTexSamplerID = glGetUniformLocation(programFrozenOpacity, "texSampler");
    frozenOpacityID      = glGetUniformLocation(programFrozenOpacity, "uOpacity");
    frozenOpRepeatID     = glGetUniformLocation(programFrozenOpacity, "uRepeat");
    frozenOpTintEnabledID = glGetUniformLocation(programFrozenOpacity, "uTintEnabled");
    frozenOpBaseColorID   = glGetUniformLocation(programFrozenOpacity, "uBaseColor");
    glUniform1i(frozenOpTexSamplerID, 0);   // GL_TEXTURE0 = layer texture
    glUniformBlockBinding(programFrozenOpacity, frozenOpMatVPID, 0);

    // Composite pass (shares frozen.vp)
    ShaderInfo shadersComposite[] = {
        { GL_VERTEX_SHADER,   "./res/shaders/mesh_uv_frozen.vp" },
        { GL_FRAGMENT_SHADER, "./res/shaders/mesh_uv_composite.fp" },
        { GL_NONE, NULL } };
    programComposite = LoadShaders(shadersComposite);
    glUseProgram(programComposite);
    compositeMatVPID    = glGetUniformBlockIndex(programComposite, "MatVP");
    compositeModelID    = glGetUniformLocation(programComposite, "Model");
    compositeCountTexID = glGetUniformLocation(programComposite, "countTex");
    compositeAccumTexID = glGetUniformLocation(programComposite, "accumTex");
    glUniform1i(compositeCountTexID, 0);  // GL_TEXTURE0 = countTex
    glUniform1i(compositeAccumTexID, 1);  // GL_TEXTURE1 = accumTex
    glUniformBlockBinding(programComposite, compositeMatVPID, 0);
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

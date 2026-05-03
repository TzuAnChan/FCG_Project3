#pragma once

#include <glm/glm.hpp>
#include <GL/glew.h>
#include <Utilty/LoadShaders.h>
#include <limits>

#include "Selector.h"

namespace CG {
	Selector::Selector() : mesh(nullptr), mode(Mode::Face)
	{
	}
	Selector::~Selector()
	{
		if (faceVAO) {
			glDeleteVertexArrays(1, &faceVAO);
		}
		if (faceVBO) {
			glDeleteBuffers(1, &faceVBO);
		}
		if (vertVAO) {
			glDeleteVertexArrays(1, &vertVAO);
		}
		if (vertVBO) {
			glDeleteBuffers(1, &vertVBO);
		}
		if (pointProgram) {
			glDeleteProgram(pointProgram);
		}
		if (lineProgram) {
			glDeleteProgram(lineProgram);
		}
	}
	void Selector::Initialize(const TriMesh* mesh)
	{
		this->mesh = mesh;

		ShaderInfo ShaderPoint[] = {
			{GL_VERTEX_SHADER, "./res/shaders/highlight_point.vp"},
			{GL_FRAGMENT_SHADER, "./res/shaders/highlight_point.fp"},
			{GL_NONE, NULL}
		};
		pointProgram = LoadShaders(ShaderPoint);

		ShaderInfo ShaderLine[] = {
			{GL_VERTEX_SHADER, "./res/shaders/highlight_line.vp"},
			{GL_FRAGMENT_SHADER, "./res/shaders/highlight_line.fp"},
			{GL_NONE, NULL}
		};
		lineProgram = LoadShaders(ShaderLine);

		glGenVertexArrays(1, &vertVAO);
		glGenVertexArrays(1, &faceVAO);

		glGenBuffers(1, &vertVBO);
		glGenBuffers(1, &faceVBO);
	}
	bool Selector::Pick(glm::vec3 origin, glm::vec3 dir)
	{
		float bestT = std::numeric_limits<float>::max();
		FaceHandle bestFace;

		for (auto face : mesh->faces()) {
			TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(face);
			VertexHandle vh0 = *it; ++it;
			VertexHandle vh1 = *it; ++it;
			VertexHandle vh2 = *it;

			glm::vec3 v0, v1, v2;
			auto p0 = mesh->point(vh0);
			v0 = { p0[0], p0[1], p0[2] };
			auto p1 = mesh->point(vh1);
			v1 = { p1[0], p1[1], p1[2] };
			auto p2 = mesh->point(vh2);
			v2 = { p2[0], p2[1], p2[2] };

			float t = 0, u = 0, v = 0;
			if (MollerTrumbore(origin, dir, v0, v1, v2, t, u, v)) {
				if (t < bestT) {
					bestT = t;
					bestFace = face;
				}
			}
		}

		if (!bestFace.is_valid()) {
			selectedFace = FaceHandle();
			selectedVertex = VertexHandle();
			return false;
		}
		selectedFace = bestFace;

		if (mode == Mode::Vertex) {
			glm::vec3 hitPoint = origin + bestT * dir;
			TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(selectedFace);
			VertexHandle vh0 = *it; ++it;
			VertexHandle vh1 = *it; ++it;
			VertexHandle vh2 = *it;

			auto vhs = { vh0, vh1, vh2 };
			float bestD = std::numeric_limits<float>::max();
			VertexHandle bestVert;

			for (auto vh : vhs) {
				auto p = mesh->point(vh);
				glm::vec3 vPos = { p[0], p[1], p[2] };
				float d = glm::length(vPos - hitPoint);
				if (d < bestD) {
					bestD = d;
					bestVert = vh;
				}
			}

			selectedVertex = bestVert;
		}

		RebuildHighlightBuffers();

		return true;
	}
	void Selector::Render(const glm::mat4& proj, const glm::mat4& view)
	{
		glm::mat4 model = glm::mat4(1.0f);  // highlight 不需要 model transform

		// Face highlight
		if (selectedFace.is_valid()) {
			glUseProgram(lineProgram);
			// 取得並設定三個 uniform：Proj, View, Model
			glUniformMatrix4fv(glGetUniformLocation(lineProgram, "Proj"), 1, GL_FALSE, &proj[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(lineProgram, "View"), 1, GL_FALSE, &view[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(lineProgram, "Model"), 1, GL_FALSE, &model[0][0]);
			glUniform4fv(glGetUniformLocation(lineProgram, "highlightColor"), 1, &faceColor[0]);
			glBindVertexArray(faceVAO);
			glLineWidth(4.0f);
			glDisable(GL_DEPTH_TEST);
			glEnable(GL_LINE_SMOOTH);
			glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
			glDrawArrays(GL_LINES, 0, 6);
			glEnable(GL_DEPTH_TEST);
			glDisable(GL_LINE_SMOOTH);
		}

		// Vertex highlight
		if (mode == Mode::Vertex && selectedVertex.is_valid()) {
			glUseProgram(pointProgram);
			// 設定 uniform
			glUniformMatrix4fv(glGetUniformLocation(pointProgram, "Proj"), 1, GL_FALSE, &proj[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(pointProgram, "View"), 1, GL_FALSE, &view[0][0]);
			glUniformMatrix4fv(glGetUniformLocation(pointProgram, "Model"), 1, GL_FALSE, &model[0][0]);
			glUniform4fv(glGetUniformLocation(pointProgram, "highlightColor"), 1, &vertColor[0]);
			glBindVertexArray(vertVAO);
			glDisable(GL_DEPTH_TEST);
			glDrawArrays(GL_POINTS, 0, 1);
			glEnable(GL_DEPTH_TEST);
		}

		glBindVertexArray(0);
		glUseProgram(0);
	}
	void Selector::SetMode(Mode m)
	{
		mode = m;
		selectedVertex = VertexHandle();
		RebuildHighlightBuffers();
	}
	Selector::Mode Selector::GetMode() const
	{
		return mode;
	}
	FaceHandle Selector::GetSelectedFace() const
	{
		return selectedFace;
	}
	VertexHandle Selector::GetSelectedVertex() const
	{
		return selectedVertex;
	}
	void Selector::SetFaceColor(glm::vec4 c) { faceColor = c; }
	void Selector::SetVertColor(glm::vec4 c) { vertColor = c; }
	bool Selector::MollerTrumbore(
		glm::vec3 rayOrigin, glm::vec3 rayDir,
		glm::vec3 v0, glm::vec3 v1, glm::vec3 v2,
		float& t, float& baryU, float& baryV)
	{
		glm::vec3 edge1 = v1 - v0;
		glm::vec3 edge2 = v2 - v0;

		// h = rayDir × edge2，用來計算行列式
		glm::vec3 h = glm::cross(rayDir, edge2);

		// det = edge1 · h，等於射線方向和三角形平面法線的相關性
		// det ≈ 0 表示射線平行於三角形，不可能相交
		float det = glm::dot(edge1, h);
		if (std::abs(det) < 1e-8f) return false;

		float invDet = 1.0f / det;

		// s = 射線起點到 v0 的向量
		glm::vec3 s = rayOrigin - v0;

		// 計算重心座標 u（對應 v1 方向的權重）
		baryU = invDet * glm::dot(s, h);
		if (baryU < 0.0f || baryU > 1.0f) return false;  // 交點在三角形外

		glm::vec3 q = glm::cross(s, edge1);

		// 計算重心座標 v（對應 v2 方向的權重）
		baryV = invDet * glm::dot(rayDir, q);
		if (baryV < 0.0f || baryU + baryV > 1.0f) return false;  // 交點在三角形外

			// t = 沿射線方向的距離，t > 0 表示交點在相機前方
			t = invDet * glm::dot(edge2, q);
		return t > 0.0f;
	}
	void Selector::RebuildHighlightBuffers()
	{
		TriMesh::ConstFaceVertexCCWIter it = mesh->cfv_ccwbegin(selectedFace);
		VertexHandle vh0 = *it; ++it;
		VertexHandle vh1 = *it; ++it;
		VertexHandle vh2 = *it;
		auto p0 = mesh->point(vh0);
		auto p1 = mesh->point(vh1);
		auto p2 = mesh->point(vh2);
		glm::vec3 v0 = { p0[0], p0[1], p0[2] };
		glm::vec3 v1 = { p1[0], p1[1], p1[2] };
		glm::vec3 v2 = { p2[0], p2[1], p2[2] };
		std::vector<glm::vec3> lines = { v0, v1, v1, v2, v2, v0 };

		// 1. 綁定 VAO（記住目前在設定哪個物件）
		glBindVertexArray(faceVAO);

		// 2. 綁定 VBO，把資料上傳到 GPU
		glBindBuffer(GL_ARRAY_BUFFER, faceVBO);
		glBufferData(GL_ARRAY_BUFFER,
			lines.size() * sizeof(glm::vec3),  // 資料大小（bytes）
			lines.data(),                       // 資料指標
			GL_DYNAMIC_DRAW);                   // 會頻繁更新用 DYNAMIC

		// 3. 告訴 GPU 這份資料的格式
		//    location=0, 3個float, 不正規化, stride=vec3大小, offset=0
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
		glEnableVertexAttribArray(0);

		// 4. 解除綁定
		glBindVertexArray(0);

		if (mode == Mode::Vertex) {
			auto p = mesh->point(selectedVertex);
			glm::vec3 vPos = { p[0], p[1], p[2] };

			glBindVertexArray(vertVAO);

			glBindBuffer(GL_ARRAY_BUFFER, vertVBO);
			glBufferData(GL_ARRAY_BUFFER,
				sizeof(glm::vec3),
				&vPos,
				GL_DYNAMIC_DRAW);

			glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
			glEnableVertexAttribArray(0);

			glBindVertexArray(0);
		}
	}
}
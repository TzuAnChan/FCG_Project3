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

		//RebuildHighlightBuffers();

		return true;
	}
	void Selector::SetMode(Mode m)
	{
		mode = m;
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
}
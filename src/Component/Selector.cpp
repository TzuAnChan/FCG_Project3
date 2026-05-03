#pragma once

#include <glm/glm.hpp>
#include <GL/glew.h>
#include <Utilty/LoadShaders.h>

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
}
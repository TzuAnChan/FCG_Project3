#version 430

out vec4 vFragColor;

uniform vec4 highlightColor;

void main(void)
{
    vFragColor = highlightColor;
}

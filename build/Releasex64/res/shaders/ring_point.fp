#version 430

out vec4 vFragColor;

uniform vec4 highlightColor;

void main(void)
{
    float d = length(gl_PointCoord - vec2(0.5, 0.5));
    if (d < 0.15 || d > 0.5) discard;
    vFragColor = highlightColor;
}

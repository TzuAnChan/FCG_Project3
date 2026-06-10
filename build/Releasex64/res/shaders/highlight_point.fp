#version 430

out vec4 vFragColor;

void main(void)
{ 
    float d = length(gl_PointCoord - vec2(0.5, 0.5));
    if (d < 0.15 || d > 0.5) discard;
    vFragColor = vec4(1.0, 0.7, 0.28, 1.0);
}
	
    
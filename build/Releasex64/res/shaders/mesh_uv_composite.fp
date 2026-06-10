#version 430

uniform isampler2D countTex;
uniform sampler2D  accumTex;

out vec4 fragColor;

void main()
{
    ivec2 coord = ivec2(gl_FragCoord.xy);
    int count = texelFetch(countTex, coord, 0).r;
    if (count == 0) discard;
    fragColor = texelFetch(accumTex, coord, 0);
}

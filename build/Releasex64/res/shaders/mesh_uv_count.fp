#version 430

layout(r32i, binding = 0) uniform iimage2D countImage;

in vec2 fragTexCoord;

void main()
{
    if (fragTexCoord.x < 0.0) discard;
    imageAtomicAdd(countImage, ivec2(gl_FragCoord.xy), 1);
}

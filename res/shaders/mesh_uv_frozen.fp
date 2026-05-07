#version 430

uniform sampler2D texSampler;
uniform bool uBlendMode;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;

out vec4 vFragColor;

void main(void)
{
    if (fragTexCoord.x < 0.0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord);

    float diff = max(0.0, dot(normalize(vVaryingNormal), normalize(vVaryingLightDir)));
    vFragColor   = diff * texColor;
    vFragColor  += vec4(0.1, 0.1, 0.1, 0.0);
    if (!uBlendMode)
        vFragColor.a = 1.0;
}

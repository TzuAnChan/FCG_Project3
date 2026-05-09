#version 430

uniform sampler2D  texSampler;
uniform isampler2D countTex;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;

out vec4 fragColor;

void main()
{
    if (fragTexCoord.x < 0.0) discard;
    int count = texelFetch(countTex, ivec2(gl_FragCoord.xy), 0).r;
    if (count <= 0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord);
    float diff = max(0.0, dot(normalize(vVaryingNormal), normalize(vVaryingLightDir)));
    vec4 lit = diff * texColor + vec4(0.1, 0.1, 0.1, 0.0);
    lit.a = texColor.a;
    fragColor = lit / float(count);
}

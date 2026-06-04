#version 430

uniform sampler2D  texSampler;
uniform isampler2D countTex;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;
in vec3 vVaryingViewDir;

out vec4 fragColor;

void main()
{
    if (fragTexCoord.x < 0.0) discard;
    int count = texelFetch(countTex, ivec2(gl_FragCoord.xy), 0).r;
    if (count <= 0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord);

    vec3 N = normalize(vVaryingNormal);
    vec3 L = normalize(vVaryingLightDir);
    vec3 V = normalize(vVaryingViewDir);
    vec3 R = normalize(reflect(-L, N));

    float diff = max(0.0, dot(N, L));
    float spec = 0.0;
    if (diff > 0.0)
        spec = pow(max(0.0, dot(R, V)), 64.0);

    vec3 lit = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
    fragColor = vec4(lit, texColor.a) / float(count);
}

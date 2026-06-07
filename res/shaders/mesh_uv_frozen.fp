#version 430

uniform sampler2D texSampler;
uniform bool uBlendMode;
uniform vec2 uRepeat;

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;
in vec3 vVaryingViewDir;

out vec4 vFragColor;

void main(void)
{
    if (fragTexCoord.x < 0.0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);

    vec3 N = normalize(vVaryingNormal);
    vec3 L = normalize(vVaryingLightDir);
    vec3 V = normalize(vVaryingViewDir);
    vec3 R = normalize(reflect(-L, N));

    float diff = max(0.0, dot(N, L));
    float spec = 0.0;
    if (diff > 0.0)
        spec = pow(max(0.0, dot(R, V)), 64.0);

    vFragColor.rgb = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
    // Alpha is coverage only — don't modulate by lighting (diff), or shadowed
    // fragments turn transparent and leak the base mesh in Blend mode.
    vFragColor.a   = texColor.a;
    if (!uBlendMode)
        vFragColor.a = 1.0;
}

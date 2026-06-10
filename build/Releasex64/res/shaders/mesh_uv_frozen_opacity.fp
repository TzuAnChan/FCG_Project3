#version 430

uniform sampler2D texSampler;
uniform float     uOpacity = 1.0;
uniform vec2      uRepeat  = vec2(1.0, 1.0);
uniform bool      uTintEnabled = false;
uniform vec3      uBaseColor   = vec3(1.0, 1.0, 1.0);

in vec2 fragTexCoord;
in vec3 vVaryingNormal;
in vec3 vVaryingLightDir;
in vec3 vVaryingViewDir;

out vec4 vFragColor;

void main(void)
{
    if (fragTexCoord.x < 0.0) discard;

    vec4 texColor = texture(texSampler, fragTexCoord * uRepeat);

    if (uTintEnabled) {
        float lum = dot(texColor.rgb, vec3(0.299, 0.587, 0.114));
        texColor.rgb = lum * uBaseColor;
    }

    vec3 N = normalize(vVaryingNormal);
    vec3 L = normalize(vVaryingLightDir);
    vec3 V = normalize(vVaryingViewDir);
    vec3 R = normalize(reflect(-L, N));

    float diff = max(0.0, dot(N, L));
    float spec = 0.0;
    if (diff > 0.0)
        spec = pow(max(0.0, dot(R, V)), 64.0);

    vFragColor.rgb = diff * texColor.rgb + vec3(0.1) + vec3(0.35) * spec;
    // Alpha is coverage/opacity only — do NOT modulate by lighting (diff),
    // otherwise shadowed fragments turn transparent and leak the base mesh
    // through even at uOpacity = 1.
    vFragColor.a   = texColor.a * uOpacity;
}

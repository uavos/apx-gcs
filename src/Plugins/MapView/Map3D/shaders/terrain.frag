#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 1) in float v_shade;
layout(location = 2) in float v_depth;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf
{
    mat4 mvp;
    vec4 tile;
    vec4 light;
    vec4 fog;
} ubuf;

layout(binding = 1) uniform sampler2D map;

void main()
{
    vec3 c = texture(map, v_uv).rgb * v_shade;
    // haze: the ground far away fades to the colour of the horizon
    float f = v_depth * ubuf.fog.w;
    f = clamp(exp(-f * f), 0.0, 1.0);
    fragColor = vec4(mix(ubuf.fog.rgb, c, f), 1.0);
}

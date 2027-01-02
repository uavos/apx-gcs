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
    vec4 parts; // quarters drawn, 1 or 0: north-west, north-east, south-west, south-east
} ubuf;

layout(binding = 1) uniform sampler2D map;

void main()
{
    // a tile drawn in place of some of its parts only
    int quarter = (v_uv.x >= 0.5 ? 1 : 0) + (v_uv.y >= 0.5 ? 2 : 0);
    if (ubuf.parts[quarter] < 0.5)
        discard;
    vec3 c = texture(map, v_uv).rgb * v_shade;
    // haze: the ground far away fades to the colour of the horizon
    float f = v_depth * ubuf.fog.w;
    f = clamp(exp(-f * f), 0.0, 1.0);
    fragColor = vec4(mix(ubuf.fog.rgb, c, f), 1.0);
}

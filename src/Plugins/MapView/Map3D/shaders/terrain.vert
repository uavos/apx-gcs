#version 440

layout(location = 0) in vec3 position; // across the tile: east, south (0..1), height [m]
layout(location = 1) in vec2 slope;    // height change across the tile: east, south [m]

layout(location = 0) out vec2 v_uv;
layout(location = 1) out float v_shade;
layout(location = 2) out float v_depth;

layout(std140, binding = 0) uniform buf
{
    mat4 mvp;
    vec4 tile;  // north-west corner: x, y; size; height scale
    vec4 light; // direction to the sun; ambient light
    vec4 fog;   // colour; density
    vec4 parts; // quarters drawn, 1 or 0: north-west, north-east, south-west, south-east
} ubuf;

void main()
{
    vec3 p = vec3(ubuf.tile.x + position.x * ubuf.tile.z,
                  ubuf.tile.y - position.y * ubuf.tile.z,
                  position.z);

    // hill shading: a flat ground is drawn as the map is
    float s = ubuf.tile.w / ubuf.tile.z;
    vec3 n = normalize(vec3(-slope.x * s, slope.y * s, 1.0));
    float sun = max(dot(n, ubuf.light.xyz), 0.0) / ubuf.light.z;
    v_shade = min(ubuf.light.w + (1.0 - ubuf.light.w) * sun, 1.12);

    v_uv = position.xy;
    gl_Position = ubuf.mvp * vec4(p, 1.0);
    v_depth = gl_Position.w;
}

#version 440

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 color;

layout(location = 0) out vec4 v_color;

layout(std140, binding = 0) uniform buf
{
    mat4 mvp;
    mat4 model; // turns the normals
    vec4 light; // direction to the sun; ambient light
} ubuf;

void main()
{
    vec3 n = normalize((ubuf.model * vec4(normal, 0.0)).xyz);
    float sun = max(dot(n, ubuf.light.xyz), 0.0);
    v_color = vec4(color.rgb * (ubuf.light.w + (1.0 - ubuf.light.w) * sun), color.a);
    gl_Position = ubuf.mvp * vec4(position, 1.0);
}

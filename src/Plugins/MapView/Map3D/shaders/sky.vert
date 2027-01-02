#version 440

layout(location = 0) in vec2 position; // corner of the view

layout(location = 0) out vec2 v_pos;

layout(std140, binding = 0) uniform buf
{
    mat4 corr;    // clip space of the graphics API
    vec4 right;   // camera axes, scaled to the edges of the view
    vec4 up;
    vec4 forward;
    vec4 horizon; // colours
    vec4 zenith;
} ubuf;

void main()
{
    v_pos = position;
    gl_Position = ubuf.corr * vec4(position, 0.0, 1.0);
}

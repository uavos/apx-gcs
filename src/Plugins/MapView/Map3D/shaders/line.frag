#version 440

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec3 v_dash; // place along the segment [px] * w, length of a dash [px], w

layout(location = 0) out vec4 fragColor;

void main()
{
    if (v_dash.y > 0.0 && fract(v_dash.x / v_dash.z / (v_dash.y * 2.0)) > 0.5)
        discard;
    fragColor = v_color;
}

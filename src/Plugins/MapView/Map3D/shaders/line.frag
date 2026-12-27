#version 440

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_dash; // place along the segment, length of a dash [px]

layout(location = 0) out vec4 fragColor;

void main()
{
    if (v_dash.y > 0.0 && fract(v_dash.x / (v_dash.y * 2.0)) > 0.5)
        discard;
    fragColor = v_color;
}

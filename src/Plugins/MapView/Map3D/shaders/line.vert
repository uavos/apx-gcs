#version 440

layout(location = 0) in vec3 position; // this end of the segment
layout(location = 1) in vec3 other;    // its other end
layout(location = 2) in vec4 params;   // side (-1, 1); 1 at the start, -1 at the end; width [px]; dash [px]
layout(location = 3) in vec4 color;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec3 v_dash;

layout(std140, binding = 0) uniform buf
{
    mat4 mvp;
    vec4 view; // half of the view size [px]; least distance in front of the camera; opacity
} ubuf;

void main()
{
    vec4 a = ubuf.mvp * vec4(position, 1.0);
    vec4 b = ubuf.mvp * vec4(other, 1.0);
    float wmin = ubuf.view.z;

    v_color = vec4(color.rgb, color.a * ubuf.view.w);
    v_dash = vec3(0.0, params.w, 1.0);

    if (a.w < wmin && b.w < wmin) {
        // all of it is behind the camera
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    // the part behind the camera is cut off: it has no place on the screen
    if (a.w < wmin)
        a = mix(a, b, (wmin - a.w) / (b.w - a.w));
    else if (b.w < wmin)
        b = mix(b, a, (wmin - b.w) / (a.w - b.w));

    // the segment is made as wide as asked on the screen, with square ends
    vec2 sa = a.xy / a.w * ubuf.view.xy;
    vec2 sb = b.xy / b.w * ubuf.view.xy;
    vec2 d = (sb - sa) * params.y;
    float len = length(d);
    d = len > 0.0001 ? d / len : vec2(1.0, 0.0);
    vec2 n = vec2(-d.y, d.x);
    vec2 offset = (n * params.x - d * params.y) * params.z * 0.5;

    // The place along the segment is counted in pixels: it is to change evenly over the
    // screen, not over the distance. Given multiplied by w, with w, the division in the
    // fragment shader takes the perspective out of it
    v_dash.x = (params.y > 0.0 ? 0.0 : len) * a.w;
    v_dash.z = a.w;

    a.xy += offset / ubuf.view.xy * a.w;
    gl_Position = a;
}

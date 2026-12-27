#version 440

layout(location = 0) in vec2 v_pos;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf
{
    mat4 corr;
    vec4 right;
    vec4 up;
    vec4 forward;
    vec4 horizon;
    vec4 zenith;
} ubuf;

void main()
{
    vec3 dir = normalize(ubuf.forward.xyz + ubuf.right.xyz * v_pos.x + ubuf.up.xyz * v_pos.y);
    // below the horizon is the haze the ground fades to
    float e = smoothstep(0.0, 0.55, dir.z);
    fragColor = vec4(mix(ubuf.horizon.rgb, ubuf.zenith.rgb, e), 1.0);
}

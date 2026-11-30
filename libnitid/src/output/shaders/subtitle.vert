#version 450
// Subtitles over the window picture: one rectangle (triangle strip), placed by push constants in clip space.
layout(push_constant) uniform Push { vec4 rect; ivec2 origin; } pc;  // rect: x0, y0, x1, y1 in clip space
void main()
{
    const vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    gl_Position = vec4(mix(pc.rect.xy, pc.rect.zw, corner), 0.0, 1.0);
}

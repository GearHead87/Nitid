#version 450
// The subtitle image is exactly the size of its rectangle: each window pixel reads its own texel (no filtering).
// Premultiplied alpha: blended with ONE, ONE_MINUS_SRC_ALPHA.
layout(push_constant) uniform Push { vec4 rect; ivec2 origin; } pc;  // origin: the rectangle's top-left pixel
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) out vec4 colour;
void main()
{
    colour = texelFetch(image, ivec2(gl_FragCoord.xy) - pc.origin, 0);
}

// A window on its way to or from its taskbar button: cut to a round shape
// that squares up as it grows, with its shadow coming in. The effect prepends
// the #version line and the IN, TEXTURE and FRAG_COLOR macros.

#include "colormanagement.glsl"
#include "saturation.glsl"

uniform sampler2D sampler;
uniform vec4 modulation;

// The window with its shadow, and the window itself, in pixels from the
// window's top left corner.
uniform vec2 expandedOrigin;
uniform vec2 expandedSize;
uniform vec2 frameSize;
uniform float radius;
// How much of the shadow shows, 0 to 1.
uniform float shadow;

IN vec2 texcoord0;

float frameDistance(vec2 p)
{
    vec2 halfSize = 0.5 * frameSize;
    vec2 q = abs(p - halfSize) - (halfSize - vec2(radius));
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

void main()
{
    vec4 result = TEXTURE(sampler, texcoord0);
    // Offscreen textures are the GL way up: y runs bottom to top.
    vec2 p = expandedOrigin + vec2(texcoord0.x, 1.0 - texcoord0.y) * expandedSize;
    float inside = clamp(0.5 - frameDistance(p), 0.0, 1.0);
    bool within = p.x >= 0.0 && p.y >= 0.0 && p.x <= frameSize.x && p.y <= frameSize.y;
    // The corners cut off are the window's own pixels, not its shadow:
    // they stay away until the shape has squared up.
    result *= within ? mix(inside, 1.0, step(0.999, shadow)) : shadow;

    result = sourceEncodingToNitsInDestinationColorspace(result);
    result = adjustSaturation(result);
    result *= modulation;
    FRAG_COLOR = nitsToDestinationEncoding(result);
}

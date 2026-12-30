// The desktop softened behind an app's icon: blurred, darker and a little
// more vivid in the middle, and as it is at the edge, so there is no edge
// to see. The effect prepends the #version line and the IN, TEXTURE and
// FRAG_COLOR macros.

uniform sampler2D sampler;
// How far it has faded in, 0 to 1.
uniform float strength;
// The size of the area and the middle of the circle in it, in logical
// units.
uniform vec2 boxSize;
uniform vec2 middle;
// 1 with the blurred desktop in the sampler, 0 to only darken.
uniform float blurred;
uniform float dim;
uniform float saturate;

IN vec2 texcoord0;

float between(float d, float a, float b, float from, float to)
{
    return mix(from, to, clamp((d - a) / (b - a), 0.0, 1.0));
}

void main()
{
    // The texture is the GL way up: y runs bottom to top.
    vec2 p = vec2(texcoord0.x, 1.0 - texcoord0.y) * boxSize - middle;
    float d = length(p) / 600.0;
    float alpha = d < 0.28 ? between(d, 0.0, 0.28, 1.0, 0.86)
        : d < 0.58 ? between(d, 0.28, 0.58, 0.86, 0.45)
        : d < 0.82 ? between(d, 0.58, 0.82, 0.45, 0.12)
        : between(d, 0.82, 1.0, 0.12, 0.0);
    // A trace of noise, less than one step of an 8 bit screen, keeps the
    // wide gradient from showing rings.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    alpha = clamp(alpha * strength + noise / 200.0 * step(0.001, alpha), 0.0, 1.0);
    if (blurred > 0.5) {
        vec3 colour = TEXTURE(sampler, texcoord0).rgb;
        float grey = dot(colour, vec3(0.2126, 0.7152, 0.0722));
        colour = clamp(mix(vec3(grey), colour, saturate) * dim, 0.0, 1.0);
        FRAG_COLOR = vec4(colour * alpha, alpha);
    } else {
        FRAG_COLOR = vec4(0.0, 0.0, 0.0, alpha * (1.0 - dim));
    }
}

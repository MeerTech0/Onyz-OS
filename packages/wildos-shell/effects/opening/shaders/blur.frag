// One direction of a Gaussian blur. Each read lands between two pixels, so
// the graphics card averages them and half the reads do. The effect
// prepends the #version line and the IN, TEXTURE and FRAG_COLOR macros.

uniform sampler2D sampler;
// One pixel of the picture read, along the direction of this pass.
uniform vec2 texel;
// The blur's standard deviation in those pixels.
uniform float spread;

IN vec2 texcoord0;

void main()
{
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = -14; i <= 14; ++i) {
        float at = float(i) * 2.0 + 0.5;
        float weight = exp(-0.5 * at * at / (spread * spread));
        sum += TEXTURE(sampler, texcoord0 + texel * at) * weight;
        total += weight;
    }
    FRAG_COLOR = sum / total;
}

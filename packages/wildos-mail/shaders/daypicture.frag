#version 440

// DayPicture.qml: a picture filling a stage, seen through a rounded window
// onto it, darkened for the words on top. All in one pass, since clipping to
// round corners with a layer would keep a copy of the picture the size of
// the window while it shrinks.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // This item, where it is on the stage and the stage's own size.
    vec2 itemSize;
    vec2 offset;
    vec2 stage;
    // The picture's size, to fill the stage without stretching it.
    vec2 artSize;
    float zoom;
    float radius;
    // How dark the picture is all over, and how much darker at the foot.
    float shade;
    float foot;
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 at = qt_TexCoord0 * itemSize;
    vec2 cover = artSize * max(stage.x / artSize.x, stage.y / artSize.y) * zoom;
    vec2 uv = (at + offset - stage * 0.5) / cover + 0.5;
    vec3 colour = texture(source, uv).rgb;
    float down = clamp((at.y + offset.y) / stage.y, 0.0, 1.0);
    colour *= 1.0 - clamp(shade + foot * smoothstep(0.35, 1.0, down), 0.0, 1.0);
    vec2 corner = abs(at - itemSize * 0.5) - itemSize * 0.5 + radius;
    float edge = length(max(corner, 0.0)) + min(max(corner.x, corner.y), 0.0) - radius;
    float inside = clamp(0.5 - edge, 0.0, 1.0);
    fragColor = vec4(colour, 1.0) * inside * qt_Opacity;
}

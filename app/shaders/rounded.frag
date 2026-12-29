#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
// A rounded rectangle from its signed distance: smooth edges at any size, an optional inner border.
layout(location = 0) in vec2 vLocal;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float radius;
    float borderWidth;
    float blur;
    vec4 fill;
    vec4 border;
    vec4 foot;
};

float box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

float noise(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

void main() {
    vec2 hs = size * 0.5;
    float d = box(vLocal - hs, hs, min(radius, min(hs.x, hs.y)));
    float coverage = blur > 0.0 ? 1.0 - smoothstep(-blur, blur, d) : clamp(0.5 - d, 0.0, 1.0);
    float inside = borderWidth > 0.0 ? clamp(0.5 - (d + borderWidth), 0.0, 1.0) : 1.0;
    vec4 ground = mix(fill, foot, clamp(vLocal.y / size.y, 0.0, 1.0));
    // A long dark gradient has fewer steps than pixels; noise hides them.
    if (fill != foot) ground.rgb += (noise(gl_FragCoord.xy) - 0.5) / 255.0 * ground.a;
    fragColor = mix(border, ground, inside) * coverage * qt_Opacity;
}

*** Info
title: Transit lab signal
*** Image
uniform vec3 signalColor;
void mainImage(out vec4 color, in vec2 uv) {
    float rib = smoothstep(0.04, 0.12, fract(uv.y * 5.0));
    float rim = smoothstep(0.05, 0.35, uv.y) * (1.0 - smoothstep(0.72, 0.96, uv.y));
    color = vec4(signalColor * (0.52 + 0.15 * rib) + vec3(0.28 * rim), 1.0);
}

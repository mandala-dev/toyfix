*** Image
void mainImage(out vec4 color, vec2 uv) {
    float line = smoothstep(0.30, 0.64, fract(uv.y * 36.0 - iTime * 0.75));
    color = vec4(mix(vec3(0.03, 0.10, 0.10), vec3(0.18, 0.72, 0.61), line), 1.0);
}

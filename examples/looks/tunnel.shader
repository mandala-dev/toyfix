*** Buffer A
void mainImage(out vec4 color, vec2 pixel) {
    vec2 p = (pixel * 2.0 - iResolution.xy) / iResolution.y;
    float radius = max(length(p), 0.02);
    float depth = 1.0 / radius;
    float ring = abs(fract(depth - iTime * 0.8) - 0.5);
    float spoke = abs(sin(8.0 * atan(p.y, p.x) + 0.3 * depth));
    float seam = 1.0 - smoothstep(0.0, 0.06, min(ring, spoke));
    color = vec4(mix(vec3(0.025, 0.08, 0.12), vec3(0.16, 0.86, 0.7), seam) * smoothstep(0.02, 0.4, radius), 1.0);
}
*** Image
// iChannel0: Buffer A
void mainImage(out vec4 color, vec2 pixel) {
    vec2 uv = pixel / iResolution.xy;
    vec3 surface = texture(iChannel0, uv).rgb;
    vec3 glow = texture(iChannel0, uv * 0.985 + 0.0075).rgb;
    color = vec4(surface + 0.25 * glow, 1.0);
}

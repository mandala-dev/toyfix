*** Image
// iChannel0: frame filter=linear wrap=clamp
void mainImage(out vec4 color, vec2 pixel) {
    vec2 uv = pixel / iResolution.xy;
    vec3 base = texture(iChannel0, uv).rgb;
    vec3 dx = base - texture(iChannel0, uv + vec2(1.5 / iResolution.x, 0.0)).rgb;
    vec3 dy = base - texture(iChannel0, uv + vec2(0.0, 1.5 / iResolution.y)).rgb;
    float edge = smoothstep(0.04, 0.3, length(dx) + length(dy));
    color = vec4(mix(vec3(0.95,0.92,0.85), vec3(0.13,0.14,0.17), edge), 1.0);
}

*** Image
uniform vec3 waterTint;
uniform float turbidity;
uniform float distortion;
void mainImage(out vec4 color, vec2 uv) {
    float swell = sin(uv.x * 32.0 + iTime + (2.0 + distortion) * sin(uv.y * 17.0 - iTime));
    color = vec4(mix(vec3(0.02,0.08,0.12), vec3(0.12,0.39,0.43), 0.5 + 0.5*swell) + waterTint + vec3(0.18,0.12,0.04)*turbidity, 1.0);
}

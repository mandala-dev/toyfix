*** Image
void mainImage(out vec4 color, vec2 uv) {
    float wave = cos(45.0 * distance(uv, vec2(0.5)) - 3.0 * iTime);
    color = vec4(mix(vec3(0.03,0.07,0.11), vec3(0.85,0.3,0.12), smoothstep(0.65,0.95,wave)),1.0);
}

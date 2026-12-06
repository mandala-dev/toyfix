*** Image
void mainImage(out vec4 color, vec2 uv) {
    vec2 cell = floor(uv * vec2(256.0, 192.0));
    float snow = fract(sin(dot(cell, vec2(17.3, 43.1)) + floor(iTime * 24.0)) * 1743.2);
    float line = mix(0.7, 1.0, mod(cell.y, 2.0));
    color = vec4(vec3(snow * line), 1.0);
}

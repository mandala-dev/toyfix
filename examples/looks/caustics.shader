*** Image
uniform vec3 causticTint;
uniform float spread;
uniform float intensityShift;
void mainImage(out vec4 color, vec2 uv) {
    vec2 phase = uv * 25.13274;
    float crossing = sin(phase.x + sin(phase.y + iTime)) + cos(phase.y - iTime);
    float light = 1.0 - smoothstep(0.0,max(0.02,0.18 + 0.1*spread),abs(crossing));
    color = vec4(mix(vec3(0.05,0.21,0.24), vec3(0.6,0.94,0.8) + causticTint,light * max(0.0,1.0+intensityShift)),1.0);
}

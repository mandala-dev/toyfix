*** Info
title: ToyFix CRT Test Card
*** Image
vec3 bars(float x) {
    if (x < 1.0/7.0) return vec3(.86);
    if (x < 2.0/7.0) return vec3(.90,.82,.18);
    if (x < 3.0/7.0) return vec3(.18,.82,.85);
    if (x < 4.0/7.0) return vec3(.24,.73,.24);
    if (x < 5.0/7.0) return vec3(.80,.23,.73);
    if (x < 6.0/7.0) return vec3(.82,.20,.19);
    return vec3(.25,.29,.82);
}
void mainImage(out vec4 color, in vec2 uv) {
    vec3 signal = bars(uv.x);
    if (uv.y < .23) signal = vec3(.05 + .82 * floor(uv.x * 8.0) / 7.0);
    if (uv.y > .92) signal *= .38;
    float scanline = .92 + .08 * cos(uv.y * 410.0);
    color = vec4(signal * scanline, 1.0);
}

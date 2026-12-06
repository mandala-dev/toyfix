*** Info
title: ToyFix CRT Signal
*** Image
void mainImage(out vec4 color, in vec2 uv) {
    vec2 p = uv - .5;
    float wave = .13 * sin(p.x * 15.0 - iTime * 3.0)
               + .045 * sin(p.x * 37.0 + iTime * 5.0);
    float trace = exp(-abs(p.y - wave) * 53.0);
    vec2 gridPosition = abs(fract(uv * vec2(10.0, 8.0) + .5) - .5);
    float grid = 1.0 - step(.025, min(gridPosition.x, gridPosition.y));
    float sweep = exp(-abs(uv.x - fract(iTime * .27)) * 13.0);
    vec3 signal = vec3(.025,.09,.11) + grid * vec3(.03,.10,.10);
    signal += trace * (.45 + .55 * sweep) * vec3(.28,1.0,.72);
    color = vec4(signal, 1.0);
}

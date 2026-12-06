*** Info
title: UV pulse
*** Common
vec3 palette(vec2 uv)
{
    return mix(vec3(0.12, 0.85, 1.0), vec3(1.0, 0.20, 0.40), uv.x);
}

*** Image
void mainImage(out vec4 color, in vec2 uv)
{
    float wave = 0.5 + 0.5 * sin(30.0 * uv.y - 6.0 * iTime);
    color = vec4(palette(uv) * (0.35 + 0.65 * wave), 1.0);
}

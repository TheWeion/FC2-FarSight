// ps_2_0
// Rubber and metal a hand's breadth from the eye, in what light comes past the head from above.
float4 light : register(c0); // the sky's share, the scene's ahead, and the picture's glow

float4 main(float4 shade : COLOR0, float3 normal : TEXCOORD0, float3 at : TEXCOORD1) : COLOR
{
    float3 n = normalize(normal);
    float3 view = -normalize(at);
    float3 colour = shade.rgb * shade.rgb;
    float facing = saturate(dot(n, view));
    float sky = 0.30 + 0.70 * saturate(n.z * 0.5 + 0.5);
    float key = saturate(dot(n, float3(0.0, -0.42, 0.91)));
    // The scene ahead catches the edges that turn away.
    float edge = 1.0 - facing;
    edge *= edge * edge;
    float gloss = saturate(dot(n, normalize(view + float3(0.0, -0.42, 0.91))));
    gloss *= gloss;
    gloss *= gloss;
    gloss *= gloss;
    gloss *= gloss;
    // The face shades what is close to it.
    float room = smoothstep(2.0, 60.0, length(at));
    float3 lit = colour * (sky * 0.8 + key * 1.6) + gloss * gloss * 0.10 + gloss * 0.03;
    lit = lit * light.x * lerp(0.25, 1.0, room) + (colour * 0.6 + 0.03) * edge * light.y;
    return float4(sqrt(lit), 1.0);
}

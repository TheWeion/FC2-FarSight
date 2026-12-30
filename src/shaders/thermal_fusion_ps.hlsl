// ps_2_a
// Over the intensified picture, a warm outline round whatever is warmer than any ground, taken as one: skin and the
// clothing beside it have no line between them.
float4 power : register(c4);
float4 core : register(c9);
float4 area : register(c11);
sampler2D heat : register(s0);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 at = (uv - area.xy) / area.zw;
    float2 texel = 1.1 / core.xy;
    float n[8];
    float2 round_[8] = {float2(-1, -1), float2(0, -1), float2(1, -1), float2(1, 0),
                        float2(1, 1), float2(0, 1), float2(-1, 1), float2(-1, 0)};
    for (int i = 0; i < 8; i++) {
        n[i] = smoothstep(0.08, 0.2, tex2D(heat, at + round_[i] * texel).g);
    }
    float2 slope = float2(n[2] + 2.0 * n[3] + n[4] - n[0] - 2.0 * n[7] - n[6],
                          n[4] + 2.0 * n[5] + n[6] - n[0] - 2.0 * n[1] - n[2]);
    float edge = smoothstep(0.8, 2.2, length(slope));
    float hot = smoothstep(0.12, 0.35, tex2D(heat, at).g);
    float inside = step(0.0, min(min(at.x, at.y), min(1.0 - at.x, 1.0 - at.y)));
    float glow = saturate(edge + 0.22 * hot) * inside * power.x;
    return float4(1.0, 0.45 + 0.2 * edge, 0.08, glow * 0.92);
}

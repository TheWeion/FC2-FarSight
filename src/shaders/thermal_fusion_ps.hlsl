// ps_2_a
// Over the intensified picture, a warm outline round whatever is hotter than what is about it.
float4 power : register(c4);
float4 core : register(c9);
float4 area : register(c11);
sampler2D heat : register(s0);
sampler2D meter : register(s1);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 at = (uv - area.xy) / area.zw;
    float2 texel = 1.1 / core.xy;
    float n[8];
    float hottest = 0.0;
    float2 round_[8] = {float2(-1, -1), float2(0, -1), float2(1, -1), float2(1, 0),
                        float2(1, 1), float2(0, 1), float2(-1, 1), float2(-1, 0)};
    for (int i = 0; i < 8; i++) {
        n[i] = tex2D(heat, at + round_[i] * texel).r;
        hottest = max(hottest, n[i]);
    }
    float2 slope = float2(n[2] + 2.0 * n[3] + n[4] - n[0] - 2.0 * n[7] - n[6],
                          n[4] + 2.0 * n[5] + n[6] - n[0] - 2.0 * n[1] - n[2]);
    float2 level = tex2D(meter, 0.5).rg;
    float spread = max(level.y, 0.05);
    float edge = smoothstep(1.3, 3.6, length(slope) / spread);
    float hot = smoothstep(1.2, 3.0, (tex2D(heat, at).r - level.x) / spread);
    // The line is as bright as what it runs round, not as its own middle.
    float body = smoothstep(1.0, 2.0, (hottest - level.x) / spread);
    float inside = step(0.0, min(min(at.x, at.y), min(1.0 - at.x, 1.0 - at.y)));
    float glow = saturate(edge * (0.2 + 0.8 * body) + 0.22 * hot) * inside * power.x;
    return float4(1.0, 0.45 + 0.2 * edge * body, 0.08, glow * 0.92);
}

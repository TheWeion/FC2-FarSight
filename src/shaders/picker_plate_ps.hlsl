// ps_2_a
// The rust smear behind the picker, ragged like the ones the game paints its own HUD over. In the HUD's units,
// 720 to the screen's height.
float4 plate : register(c13); // its size, opacity, 1 for the chosen row's

float Hash(float2 p)
{
    float3 q = frac(p.xyx * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

float Noise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + 1.0), f.x), f.y);
}

float4 main(float2 p : TEXCOORD0) : COLOR
{
    float grain = Noise(p * 1.3 + 100.0);
    float patches = Noise(p * float2(0.05, 0.16) + 100.0);
    float2 edge = abs(p - plate.xy * 0.5) - plate.xy * 0.5;
    float smear = saturate((-2.0 - max(edge.x, edge.y) - grain * 5.0 - Noise(p * 0.21) * 4.0) * 0.4);
    float3 dark = lerp(float3(0.10, 0.055, 0.035), float3(0.21, 0.10, 0.06), patches * 0.6 + grain * 0.4);
    float3 lit = lerp(float3(0.36, 0.15, 0.07), float3(0.58, 0.25, 0.10), patches * 0.6 + grain * 0.4);
    return float4(lerp(dark, lit, plate.w), smear * (0.68 + 0.24 * patches) * plate.z);
}

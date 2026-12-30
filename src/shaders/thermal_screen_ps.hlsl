// ps_2_a
// The thermal imager's little screen: level and gain set by the view, detail kept in what is far hotter, and a palette.
float4 screen : register(c0);
float4 power : register(c4);
float4 phosphor : register(c5); // what white is seen as
float4 core : register(c9);
float4 palette : register(c10); // 1 for white hot, black hot, red hot, ironbow
float4 area : register(c11);
sampler2D heat : register(s0);
float4 stage : register(c13);   // the glass's size, 1 where there is one
sampler2D meter : register(s1);
sampler2D glass : register(s2); // what is seen in a scope's, as thermal_glass_ps has it

// Each pixel of the core stays a square with softened edges.
float4 Read(sampler2D from, float2 at, float2 size)
{
    float2 cell = at * size - 0.5;
    float2 whole = floor(cell);
    float2 part = saturate((cell - whole - 0.5) * 1.7 + 0.5);
    return tex2D(from, (whole + part + 0.5) / size);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 at = (uv - area.xy) / area.zw;
    float2 texel = 1.0 / core.xy;
    float here = Read(heat, at, core.xy).r;
    float beside = tex2D(heat, at + float2(texel.x, 0.0) * 1.5).r + tex2D(heat, at - float2(texel.x, 0.0) * 1.5).r +
                   tex2D(heat, at + float2(0.0, texel.y) * 1.5).r + tex2D(heat, at - float2(0.0, texel.y) * 1.5).r;
    float detail = here - beside * 0.25;

    float2 level = tex2D(meter, 0.5).rg;
    float t = 0.34 + (here - level.x) / (4.2 * max(level.y, 0.035));
    // The hot end bends over short of white, and the detail goes on top at a gain of its own: else one hot thing would
    // be a flat patch, and would flatten all the rest.
    t = t > 0.6 ? 0.92 - 0.32 * exp((0.6 - t) / 0.32) : t;
    t = saturate(t + 0.8 * detail / (4.2 * clamp(level.y, 0.035, 0.07)));
    float3 seen = Read(glass, at, stage.xy).rgb * stage.z;
    t = saturate(t * (1.0 - seen.g) + seen.r);

    float3 white = t;
    float3 black = 1.0 - t;
    float3 red = lerp(t * 0.85, float3(1.0, 0.10 + 0.14 * saturate(t * 8.0 - 7.0), 0.05), smoothstep(0.72, 0.84, t));
    float3 bow = float3(sqrt(saturate(t * 1.12)), t * t * (1.6 - 0.6 * t),
                        max(0.75 * sin(6.2832 * saturate(t * 1.15)), 0.0) + saturate(t * 5.0 - 4.0));
    float3 colour = white * palette.x + black * palette.y + red * palette.z + saturate(bow) * palette.w;
    // A sight's marks are white with dark beside them, so that they are read on hot and cold alike.
    float2 next = 1.0 / stage.xy;
    float beside_ = max(max(tex2D(glass, at + float2(next.x, 0.0)).b, tex2D(glass, at - float2(next.x, 0.0)).b),
                        max(tex2D(glass, at + float2(0.0, next.y)).b, tex2D(glass, at - float2(0.0, next.y)).b)) * stage.z;
    colour = lerp(colour * (1.0 - 0.75 * beside_), 1.0, seen.b);
    return float4((0.035 + 0.9 * colour) * power.x * phosphor.rgb, 1.0);
}

// ps_2_a
// The thermal imager's little screen: level and gain set by the view, detail kept in what is far hotter, and a palette.
float4 screen : register(c0);
float4 power : register(c4);
float4 phosphor : register(c5); // what white is seen as
float4 core : register(c9);
float4 palette : register(c10); // 1 for white hot, black hot, red hot, ironbow
float4 area : register(c11);
sampler2D heat : register(s0);
float4 lens : register(c15);    // a scope's with a picture of its own
sampler2D meter : register(s1);
sampler2D scene : register(s2);

// Each pixel of the core stays a square with softened edges.
float Read(float2 at)
{
    float2 cell = at * core.xy - 0.5;
    float2 whole = floor(cell);
    float2 part = saturate((cell - whole - 0.5) * 1.7 + 0.5);
    return tex2D(heat, (whole + part + 0.5) / core.xy).r;
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 at = (uv - area.xy) / area.zw;
    float2 texel = 1.0 / core.xy;
    float here = Read(at);
    float beside = tex2D(heat, at + float2(texel.x, 0.0) * 1.5).r + tex2D(heat, at - float2(texel.x, 0.0) * 1.5).r +
                   tex2D(heat, at + float2(0.0, texel.y) * 1.5).r + tex2D(heat, at - float2(0.0, texel.y) * 1.5).r;
    float detail = here - beside * 0.25;

    float2 level = tex2D(meter, 0.5).rg;
    float t = 0.34 + (here - level.x) / (4.2 * max(level.y, 0.035));
    // The hot end bends over short of white, and the detail goes on top at a gain of its own: else one hot thing would
    // be a flat patch, and would flatten all the rest.
    t = t > 0.6 ? 0.92 - 0.32 * exp((0.6 - t) / 0.32) : t;
    t = saturate(t + 0.8 * detail / (4.2 * clamp(level.y, 0.035, 0.07)));
    // In that lens it shows what the module does, as fine as it can.
    float3 module = tex2D(scene, area.xy + (floor(at * core.xy) + 0.5) / core.xy * area.zw).rgb;
    float2 off = (uv - 0.5) * float2(screen.x, 1.0) - lens.xy;
    t = dot(off, off) < lens.z * lens.z ? max(module.r, max(module.g, module.b)) : t;

    float3 white = t;
    float3 black = 1.0 - t;
    float3 red = lerp(t * 0.85, float3(1.0, 0.10 + 0.14 * saturate(t * 8.0 - 7.0), 0.05), smoothstep(0.72, 0.84, t));
    float3 bow = float3(sqrt(saturate(t * 1.12)), t * t * (1.6 - 0.6 * t),
                        max(0.75 * sin(6.2832 * saturate(t * 1.15)), 0.0) + saturate(t * 5.0 - 4.0));
    float3 colour = white * palette.x + black * palette.y + red * palette.z + saturate(bow) * palette.w;
    return float4((0.035 + 0.9 * colour) * power.x * phosphor.rgb, 1.0);
}

// ps_2_a
// What thermal goggles make out in a scope's glass, by the pixels and the noise of their own core: in red its module's
// picture, in green how far that covers, and in blue the sight's marks, which stay a line of this texture wide. Or in the eyepiece of a
// thermal sight, whose picture, cover and marks are all in the second texture.
float4 random : register(c6);
float4 core : register(c9);
float4 area : register(c11);  // the picture's top left and size on the screen
float4 stage : register(c13); // this texture's size, which is no smaller than the core's, 1 where there are marks, 1 for a thermal sight
float4 screen : register(c0);
float4 lens : register(c15);
sampler2D scene : register(s0);
sampler2D marks : register(s1); // as Aiming Overhaul drew them, over nothing
sampler2D noise : register(s2);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 cell = (floor(uv * core.xy) + 0.5) / core.xy;
    float each = tex2D(noise, cell * core.xy / 256.0 + random.zw).r - 0.5;
    float module = 0.0, inside = 0.0, mark = 0.0;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            float2 off = (float2(x, y) + 0.5) / 4.0 - 0.5;
            float2 at = area.xy + (cell + off / core.xy) * area.zw;
            float2 from = (at - 0.5) * float2(screen.x, 1.0) - lens.xy;
            float within = dot(from, from) < lens.z * lens.z ? 1.0 / 16.0 : 0.0;
            float3 seen = tex2D(scene, at).rgb;
            float3 sight = tex2D(marks, at).rgb;
            within = lerp(within, sight.g / 16.0, stage.w);
            module += within * lerp(max(seen.r, max(seen.g, seen.b)), sight.r, stage.w);
            inside += within;
            // A hairline covers a third of its pixels; a lit mark adds more light than it covers.
            float4 line_ = tex2D(marks, area.xy + (uv + off / stage.xy) * area.zw);
            mark = max(mark, lerp(max(line_.a, max(line_.r, max(line_.g, line_.b))), line_.b, stage.w));
        }
    }
    return float4(module + inside * core.z * 0.35 * each, inside, saturate(2.5 * mark - 0.1) * stage.z, 1.0);
}

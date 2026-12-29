// ps_2_a
// The picker's letters and icons, worn like the game's own. The atlas holds distances to the letters' edges in red;
// an icon's light in green and its shape in blue.
float4 look : register(c13); // softness of a letter's edge, 1 for icons
sampler2D atlas : register(s0);
sampler2D noise : register(s1);

float4 main(float4 colour : COLOR0, float2 uv : TEXCOORD0) : COLOR
{
    float4 cell = tex2D(atlas, uv);
    float wear = tex2D(noise, uv * 3.1).r * 0.6 + tex2D(noise, uv * 0.9).g * 0.4;
    float letter = smoothstep(0.5 - look.x, 0.5 + look.x, cell.r - saturate(wear - 0.52) * 0.35);
    float shade = lerp(1.0, cell.g, look.y);
    return float4(colour.rgb * shade * (0.86 + 0.2 * wear), colour.a * lerp(letter, cell.b, look.y));
}

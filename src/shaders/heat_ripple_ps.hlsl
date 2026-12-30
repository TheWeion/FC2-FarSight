// ps_2_0
// One ring of a round's wake in the heat, bent as Bullet Time's own shader bends the picture behind it, whose vertices these are.
// That one also has its crests catch the light: no heat, and a bright band where all else is even.
sampler2D heat : register(s0);
sampler2D gun : register(s1); // the depth of the first person's gun and arms, which hide the world's heat; 1 where there are none, 0 without it

// `at` is the place in the ring, minus one to one, then in the picture; `axes` the ring's two half sides in
// the picture; the colour's alpha how strong it is.
float4 main(float4 at : TEXCOORD0, float4 axes : TEXCOORD1, float4 tint : COLOR0) : COLOR
{
    float r = length(at.xy);
    float envelope = saturate(1.0 - abs(r - 0.62) / 0.38);
    envelope = envelope * envelope * (3.0 - 2.0 * envelope);
    float wave = cos((r - 0.62) * 17.0) * envelope * tint.a;
    float2 away = at.xy / max(r, 0.01);
    // By its own two dot products: as one sum of two products d3dx9_36 multiplies the lower half by the upper.
    float2 from = at.zw - float2(dot(away, axes.xz), dot(away, axes.yw)) * (wave * 0.42);
    float4 bent = tex2D(heat, abs(tex2D(gun, from).r - 0.5) < 0.4999 ? at.zw : from);
    return float4(bent.rg, 0.0, saturate(envelope * tint.a * 3.0));
}

// ps_2_a
// The picture at a quarter of its size: its colour, and in alpha what a photocathode makes of it.
float4 screen : register(c0); // width over height
float4 stage : register(c13); // one texel of the full picture
float4 lens : register(c15);  // a scope's with a picture of its own, which is no light of the night's
sampler2D scene : register(s0);

// Gallium arsenide sees red and near infrared. A finished picture has no infrared, so leaves, which are bright
// in it, are told by their green.
float Response(float3 colour)
{
    colour *= colour;
    return dot(colour, float3(0.56, 0.32, 0.12)) + 1.2 * max(colour.g - max(colour.r, colour.b), 0.0);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 sum = 0.0;
    float2 corners[4] = {float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1)};
    for (int i = 0; i < 4; i++) {
        float3 colour = tex2D(scene, uv + corners[i] * stage.xy).rgb;
        sum += float4(colour, Response(colour));
    }
    float2 off = (uv - 0.5) * float2(screen.x, 1.0) - lens.xy;
    sum.a *= dot(off, off) < lens.z * lens.z ? 0.03 : 1.0;
    return sum * 0.25;
}

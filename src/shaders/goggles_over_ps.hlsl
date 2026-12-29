// ps_2_0
// Lays the housing over the frame, open where light_eyepiece_ps shows the picture.
float4 circle : register(c0); // width over height, the tubes' half spacing, the radius, how far down it is
float4 rest : register(c1);   // the cover and the light left to the housing when down
float4 tilt : register(c2);   // the picture's middle in heights below the screen's, its squash
sampler2D housing : register(s0);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 seen = tex2D(housing, uv);
    float2 place = (uv - 0.5) * float2(circle.x, 1.0);
    place = float2(abs(place.x) - circle.y, (place.y - tilt.x) / tilt.y);
    float inside = smoothstep(circle.z * 1.05, circle.z * 0.985, length(place));
    float2 left = lerp(1.0, rest.xy, circle.w) * (1.0 - inside);
    return float4(seen.rgb * left.y, seen.a * left.x);
}

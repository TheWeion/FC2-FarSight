// ps_2_0
// Too close to focus on: a bell of nine along one axis. Its colour is already multiplied by its cover.
float4 reach : register(c0); // the step from one to the next
sampler2D picture : register(s0);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 sum = tex2D(picture, uv) * 0.2;
    float weights[4] = {0.175, 0.12, 0.07, 0.035};
    for (int i = 0; i < 4; i++) {
        float2 away = reach.xy * (i + 1);
        sum += (tex2D(picture, uv + away) + tex2D(picture, uv - away)) * weights[i];
    }
    return sum;
}

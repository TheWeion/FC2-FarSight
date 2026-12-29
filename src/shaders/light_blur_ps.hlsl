// ps_2_a
// Half of a wide blur, along one axis: the veil a bright light throws over the whole tube.
float4 stage : register(c13); // one step
sampler2D light : register(s0);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 sum = tex2D(light, uv);
    float total = 1.0;
    for (int i = 1; i <= 9; i++) {
        float weight = exp(-i * i / 26.0);
        sum += weight * (tex2D(light, uv + stage.xy * i) + tex2D(light, uv - stage.xy * i));
        total += 2.0 * weight;
    }
    return sum / total;
}

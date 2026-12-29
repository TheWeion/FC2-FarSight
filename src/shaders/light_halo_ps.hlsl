// ps_2_a
// The halo of a proximity-focused tube: electrons that bounce off the channel plate land in a disc of one size
// round every light too bright for it.
float4 tube : register(c2);     // highest gain, scintillation, bloom, blemish
float4 phosphor : register(c5); // w the lowest gain
float4 stage : register(c13);    // the disc's radius on each axis
sampler2D light : register(s0);
sampler2D meter : register(s1);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float gain = clamp(0.26 / (tex2D(meter, 0.5).r + 0.0004), phosphor.w, tube.x);
    float sum = 0.0;
    for (int i = 0; i < 40; i++) {
        float turn = i * 2.39996;
        float2 at = sqrt((i + 0.5) / 40.0) * float2(cos(turn), sin(turn));
        sum += clamp(tex2D(light, uv + at * stage.xy).a * gain - 1.6, 0.0, 12.0);
    }
    return sum / 40.0;
}

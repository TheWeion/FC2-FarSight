// ps_2_a
// A sight's little screen as the eye has it through the lens of the eyepiece: drawn out and coloured towards the edge as one
// strong lens does it, shaded where the eye is off its axis, with the light round the shooter on the glass, and the wear on that.
float4 lit_as : register(c2);   // the marks' colour
float4 power : register(c4);    // brightness, how much of the light round it counts
float4 phosphor : register(c5); // what white is seen as; 1 for thermal goggles: the picture, 1 and the marks, each by itself
float4 box : register(c8);      // the screen, in the eyepiece's widths; 1 for a tube's, which is round
float4 shown_as : register(c10); // the colour of the screen's phosphor, linear
float4 stage : register(c13);   // how far the eye is off its axis, in the eyepiece's widths; how worn, 0 to 3; 1 for a Soviet sight
sampler2D shown : register(s0); // the picture, its marks' light and what they cover
sampler2D worn : register(s1);  // scratches, gouges and cracks, for each state of wear one more
sampler2D around : register(s2); // the finished frame, very small

float3 Screen(float2 p)
{
    float2 inside = smoothstep(0.5, 0.49, abs(p / box.xy));
    return tex2D(shown, p / box.xy + 0.5).rgb * inside.x * inside.y * (box.z * length(p) < 0.455);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 p = uv - 0.5;
    float far = dot(p, p) * 4.0; // 1 at the rim, squared

    // Each sight has its own of the same scratches. A crack's two sides do not lie true: what is behind them jumps.
    float2 at = lerp(uv, float2(1.0 - uv.y, uv.x), stage.w);
    float3 there = saturate(stage.z - float3(0.0, 1.0, 2.0));
    float3 marks = tex2D(worn, at).rgb * there;
    float2 edge = float2(tex2D(worn, at + float2(0.005, 0.0)).b - tex2D(worn, at - float2(0.005, 0.0)).b,
                         tex2D(worn, at + float2(0.0, 0.005)).b - tex2D(worn, at - float2(0.0, 0.005)).b) * there.z;

    float2 q = (p - stage.xy) * (1.0 - 0.09 * far) + 0.020 * edge;
    float3 colour = 0.0, lit = 0.0;
    for (int i = 0; i < 4; i++) {
        float2 off = (float2(i % 2, i / 2) - 0.5) * (0.0016 + 0.009 * far * far);
        float3 red = Screen(q * (1.0 + 0.008 * far) + off);
        float3 green = Screen(q + off);
        float3 blue = Screen(q * (1.0 - 0.008 * far) + off);
        colour += 0.25 * float3(red.r, green.r, blue.r) * (1.0 - float3(red.b, green.b, blue.b));
        lit += 0.25 * float3(red.g, green.g, blue.g);
    }
    // A phosphor driven hard whitens.
    float3 light_ = colour * colour;
    colour = sqrt(shown_as.rgb * light_ + (1.0 - shown_as.rgb) * light_ * light_ * light_ * 0.45);
    // Off its axis the eye loses one side to the dark, and the edge is always a little darker.
    float dim = (1.0 - 0.4 * far * far) * smoothstep(1.02, 0.78, 2.0 * length(p - 2.2 * stage.xy)) * power.x;
    colour *= dim;
    lit *= dim;

    float3 light = 0.0;
    for (int k = 0; k < 9; k++) {
        light += tex2D(around, (float2(k % 3, k / 3) + 0.5) / 3.0).rgb / 9.0;
    }
    light *= power.y;
    // What is behind the shooter lies on the glass, faint and blue from its coating, and brightest in a bow under the rim.
    float bow = saturate(1.0 - abs(length(p - float2(0.0, 0.09)) - 0.49) * 16.0) * saturate(-2.6 * p.y - 0.4);
    colour += tex2D(around, 0.5 - 0.8 * p).rgb * float3(0.55, 0.75, 1.0) * power.y * (0.018 + 0.15 * bow);

    // What is scratched scatters what falls on it from both sides, and one lip of a crack is bright, the other dark.
    float hurt = saturate(0.65 * marks.r + 0.9 * marks.g + 0.7 * marks.b);
    float3 scattered = 0.50 * light + 0.62 * power.x;
    colour = lerp(colour, scattered, 0.8 * hurt);
    float lip = dot(edge, float2(0.7, 0.7));
    colour = colour * (1.0 - 0.6 * saturate(lip)) + scattered * saturate(-lip);
    lit *= 1.0 - 0.6 * hurt;

    // Past the glass the inside of its tube, on whose lower half the sky falls.
    float rim = smoothstep(0.88, 0.92, far);
    colour = lerp(colour, light * (0.02 + 0.11 * saturate(2.0 * p.y)), rim);
    lit *= 1.0 - rim;
    return lerp(float4((colour + 0.95 * lit * lit_as.rgb) * phosphor.rgb, 1.0), float4(colour.g, 1.0, lit.g, 1.0), phosphor.a);
}

// ps_2_a
// The image intensifier: what is on its phosphor screen, where the eyepiece will find it.
float4 screen : register(c0);   // width over height, one pixel in heights, one pixel in each axis's own
float4 tube : register(c2);     // highest gain, scintillation, bloom, blemish
float4 optics : register(c3);   // blur in heights, distortion, falloff to the edge, afterglow
float4 power : register(c4);    // brightness, blur while it focuses, magnification, grain's size
float4 phosphor : register(c5); // w how bright it all is by day
float4 random : register(c6);   // two places in the noise
float4 middle : register(c14);  // the picture's middle in heights from the screen's, its radius, the inside of a halo
float4 lens : register(c15);    // a scope's with a picture of its own: its middle in heights from the screen's, its radius
float4 torch : register(c18);   // the sharpness lost to the wearer's flashlight; z the light that is wholly too much; w how well gating holds what is lit
sampler2D scene : register(s0);
sampler2D meter : register(s1);
sampler2D halo : register(s2);
sampler2D veil : register(s3);
sampler2D noise : register(s4);
sampler2D last : register(s5);

float Response(float3 colour)
{
    colour *= colour;
    return dot(colour, float3(0.56, 0.32, 0.12)) + 1.2 * max(colour.g - max(colour.r, colour.b), 0.0);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 place = (uv - 0.5) * float2(screen.x, 1.0);
    float2 fromMiddle = (place - middle.xy) / middle.z;

    // By night the automatic gain holds the picture even. Daylight and a flashlight are more than it can turn down, and wash out.
    float lit = tex2D(meter, 0.5).r;
    float strong = smoothstep(0.03, torch.z, lit);
    float gain = min(lerp(0.26, phosphor.w, strong) / (lit + 0.0004), tube.x);

    // As sharp as the tube resolves, less so toward the rim, until the voltages settle, and with those turned down against a strong light.
    float radius = optics.x * (1.0 + 1.5 * tube.w * dot(fromMiddle, fromMiddle)) + power.y + torch.x * strong;
    float2 across = radius * float2(1.0 / screen.x, 1.0);
    float seen = Response(tex2D(scene, uv).rgb) * 1.5;
    float2 taps[8] = {float2(0.7, 0.0),  float2(-0.7, 0.0), float2(0.0, 0.7),   float2(0.0, -0.7),
                      float2(0.9, 0.9), float2(-0.9, 0.9), float2(0.9, -0.9), float2(-0.9, -0.9)};
    for (int i = 0; i < 8; i++) {
        seen += Response(tex2D(scene, uv + taps[i] * across).rgb) * (i < 4 ? 1.0 : 0.6);
    }
    seen /= 7.9;

    float strained = sqrt(gain / 60.0); // the harder it works, the fewer photons make each point

    // A module's picture in a scope is lit for the eye already.
    float2 off = place - lens.xy;
    float light = dot(off, off) < lens.z * lens.z ? 1.6 * seen : min(seen * gain, 3.0);
    light += tube.z * (0.55 * tex2D(halo, uv).r + 0.75 * tube.z * min(tex2D(veil, uv).a * gain, 4.0));
    // The tube's own electrons, which show in the dark.
    light += 0.012 * strained;

    // Scintillation: photons arrive one by one, so the scatter goes with the root of the light.
    float2 grain = place / power.w;
    float4 fine = tex2D(noise, grain + random.xy);
    float4 coarse = tex2D(noise, grain * 0.43 + random.zw);
    float scatter = (fine.r - 0.5) * 1.5 + (coarse.g - 0.5) * 1.1;
    light += scatter * tube.y * strained * sqrt(light + 0.01) * 1.15;
    // An ion now and then flashes white.
    light += smoothstep(1.0 - 0.012 * tube.y, 1.0, fine.b) * tube.y * strained * 1.4;

    float over = max(light - 0.3, 0.0);
    light -= over - over / (1.0 + torch.w * over);
    light = (1.0 - exp(-1.5 * pow(max(light, 0.0), 1.2))) * power.x;
    float before = tex2D(last, uv).a;
    light = lerp(light, before * before, optics.w);

    // A phosphor driven hard whitens.
    float3 colour = phosphor.rgb * light + (1.0 - phosphor.rgb) * light * light * light * 0.45;
    return float4(sqrt(colour), sqrt(light));
}

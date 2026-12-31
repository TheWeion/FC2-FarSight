// ps_2_a
// The eyepiece before the eye: the round picture, or two overlapping, in the dark of the housing, and what is
// seen past it. It moves with the housing. Over a scope's lens it is the lens alone.
float4 screen : register(c0); // width over height, one pixel in heights
float4 centre : register(c1); // the housing's middle in heights from the screen's, half the tubes' spacing, radius
float4 tube : register(c2);   // w blemish
float4 optics : register(c3); // y distortion, z falloff to the edge
float4 power : register(c4);  // z magnification
float4 eye : register(c7);    // the tilt's squash, the rim's softness, light past the housing, 1 for a housing
float4 box : register(c8);    // half the picture's own size, in radii; how far to blur what is past; the housing's reach
float4 stage : register(c13);  // 1 for a display, which moves with the housing; through a tube the world stays where it is
float4 middle : register(c14);
float4 slow : register(c16);  // how far into bullet time, and the pulse as it starts
float4 work : register(c17);  // where the hand is at the button or knob, in heights from the middle; how much is seen there, how far round it
float4 torch : register(c18); // y how much of the honeycomb a flashlight's beam brings out
sampler2D scene : register(s0);
sampler2D picture : register(s1);
sampler2D around : register(s2);
sampler2D pattern : register(s3);

float2 ToUv(float2 place) { return place / float2(screen.x, 1.0) + 0.5; }

// One tube: its picture's share here, and what its fibre bundle, by how much that shows, and burnt spots leave of the light.
float2 Tube(float2 q, bool other, float comb)
{
    float r = length(q);
    float2 rim = smoothstep(eye.y, -eye.y, float2(r - 1.0, max(abs(q.x) - box.x, abs(q.y) - box.y)));
    float2 fixed_ = tex2D(pattern, (other ? q.yx : q) * 0.5 + 0.5).rg;
    float kept = (1.0 - comb * fixed_.r) * (1.0 - 0.95 * saturate((fixed_.g + tube.w - 1.0) * 5.0));
    return float2(rim.x * rim.y, kept * (1.0 - optics.z * r * r * r * r));
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 place = (uv - 0.5) * float2(screen.x, 1.0);

    float2 q = (place - centre.xy) / centre.w;
    q.y /= eye.x;
    // The picture lies over the world, bowed by the lenses.
    float2 bowed = lerp((place - middle.xy) / middle.z, q, stage.x);
    bowed *= power.z * (1.0 + optics.y * dot(bowed, bowed)) / (1.0 + optics.y);
    float2 at = ToUv(middle.xy + bowed * middle.z);
    // Bullet Time's effect as these goggles have it: the picture drawn toward its middle, in its own one colour,
    // and dark to the rim.
    float edge = saturate(dot(bowed, bowed));
    float2 reach = bowed * middle.z / float2(screen.x, 1.0) * (edge * slow.x * 0.09 + slow.y * 0.12);
    float3 seen = tex2D(picture, at).rgb * 0.23;
    seen += tex2D(picture, at - reach * 0.2).rgb * 0.2;
    seen += tex2D(picture, at - reach * 0.4).rgb * 0.17;
    seen += tex2D(picture, at - reach * 0.6).rgb * 0.17;
    seen += tex2D(picture, at - reach * 0.8).rgb * 0.1;
    seen += tex2D(picture, at - reach).rgb * 0.13;
    seen *= (1.0 - edge * slow.x * 0.55) * (1.0 + 0.6 * slow.y);
    seen *= seen;

    float2 offset = float2(centre.z / centre.w, 0.0);
    float comb = 0.45 * tube.w + torch.y * saturate(seen.g);
    float2 left = Tube(q + offset, false, comb);
    float2 right = Tube(q - offset, true, comb);
    // Each eye has its own; where both see, they are fused, and the rim of each shows a little.
    float both = left.x + right.x;
    float share = max(left.x, right.x);
    float kept = (left.x * left.y + right.x * right.y) / max(both, 0.001);
    float2 rims = abs(float2(length(q + offset), length(q - offset)) - 1.0) / 0.035;
    float seam = 1.0 - 0.16 * dot(exp(-rims * rims), 1.0) * step(0.001, offset.x);
    float3 colour = seen * kept * share * seam;

    // The picture lights the inside of the eyecup.
    float2 nearest = q - offset * sign(q.x);
    float out_ = length(nearest);
    float2 facing = nearest / max(out_, 0.001);
    float3 spill = 0.0;
    float2 pivot = lerp(centre.xy, middle.xy, stage.x);
    float squash = lerp(eye.x, 1.0, stage.x);
    for (int i = -3; i <= 3; i++) {
        float2 inside = facing * 0.5 + float2(-facing.y, facing.x) * 0.22 * i;
        inside = clamp(inside, -0.85 * box.xy, 0.85 * box.xy) + offset * sign(q.x);
        float3 lit = tex2D(picture, ToUv(pivot + inside * float2(1.0, squash) * centre.w)).rgb;
        spill += min(lit * lit, 0.3); // not a star's streak
    }
    float dark = 1.0 - share;
    float beyond = max(max(out_ - 1.0, max(abs(nearest.x) - box.x, abs(nearest.y) - box.y)), 0.0);
    colour += spill / 7.0 * eye.w * dark * (0.05 * exp(-14.0 * beyond) + 0.012 * exp(-3.0 * beyond));

    // Past the housing, the world by the naked eye, out of focus.
    float2 hand = (place - work.xy) / work.w;
    float pool = exp(-dot(hand, hand));
    float soft = box.z * (1.0 - 0.7 * pool * step(0.001, work.z));
    float3 past = 0.0;
    float2 taps[8] = {float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1),
                      float2(0.7, 0.7), float2(-0.7, 0.7), float2(0.7, -0.7), float2(-0.7, -0.7)};
    for (int k = 0; k < 8; k++) {
        past += tex2D(around, uv + taps[k] * 0.014 * soft * float2(1.0 / screen.x, 1.0)).rgb;
    }
    past = lerp(tex2D(scene, uv).rgb, past / 8.0, saturate(box.z * 2.0));
    float clear = smoothstep(box.w, box.w + 0.32, out_);
    colour += past * past * max(eye.z * clear, work.z * pool) * dark;

    return float4(sqrt(colour), max(eye.w, share));
}

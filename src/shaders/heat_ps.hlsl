// ps_3_0
// One thing's heat. What it is sets the level, and the finished picture lends it relief: a surface brighter than what
// is round it is taken for a little warmer, whatever the exposure. Green has how much warmer than the ground it is,
// without relief, for what must not take a bright edge for a warm one.
float4 picture : register(c0); // one over its size, how far round to look in pixels, the least light that counts
float4 warmth : register(c1);  // level, relief, warmth over the ground's, 1 for the gun with the hot barrel
sampler2D scene : register(s0);

static const float2 kRound[8] = {{1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0},
                                 {0.5, 0.5}, {-0.5, 0.5}, {0.5, -0.5}, {-0.5, -0.5}};

float Light(float2 uv) { return dot(clamp(tex2Dlod(scene, float4(uv, 0.0, 0.0)).rgb, 0.0, 64.0), float3(0.35, 0.5, 0.15)); }

float4 main(float2 pixel : VPOS) : COLOR
{
    float2 uv = (pixel + 0.5) * picture.xy;
    float here = Light(uv);
    float mean = 0.0;
    for (int i = 0; i < 8; i++) {
        // Quite black is where the first person's gun will be, which has no colour yet: it is no edge.
        float beside = Light(uv + kRound[i] * picture.xy * picture.z);
        mean += (beside > 0.0 ? beside : here) / 8.0;
    }
    float relief = here > 0.0 ? clamp(log2((here + picture.w) / (mean + picture.w)), -1.5, 1.5) : 0.0;
    return float4(saturate(warmth.x + warmth.y * relief), warmth.zw, 1.0);
}

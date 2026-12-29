// ps_2_a
// One pixel: how much light falls on the tube, or how warm the view is and how widely that varies, eased from the
// last frame's.
float4 area : register(c11);  // the picture's top left and size on the screen
float4 adapt : register(c12); // share to go up and down by, 1 to start afresh, the brightest light counted
sampler2D light : register(s0);
sampler2D last : register(s1);

float4 main(float2 unused : TEXCOORD0) : COLOR
{
    float2 sum = 0.0;
    float total = 0.0;
    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 7; x++) {
            float2 at = (float2(x, y) + 0.5) / 7.0;
            // The middle counts for more, and a lamp for no more than what saturates the tube.
            float weight = 1.3 - 2.0 * dot(at - 0.5, at - 0.5);
            float value = min(tex2D(light, area.xy + at * area.zw).a, adapt.w);
            sum += float2(value, value * value) * weight;
            total += weight;
        }
    }
    sum /= total;
    float2 now = float2(sum.x, sqrt(max(sum.y - sum.x * sum.x, 0.0)));
    float2 before = tex2D(last, 0.5).rg;
    float2 share = max(now > before ? adapt.x : adapt.y, adapt.z);
    return float4(lerp(before, now, share), 0.0, 1.0);
}

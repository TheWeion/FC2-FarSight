// ps_2_a
// One frame of the thermal core, a pixel for each of its bolometers: the heat, and in green how much of it is no ground's.
float4 core : register(c9);  // its size in pixels, noise, drift since its shutter last closed
float4 random : register(c6);
float4 area : register(c11); // the picture's top left and size on the screen
float4 stage : register(c13); // 1 where the heat is known, 0 to guess it from the picture; how far its lens blurs, across and down
sampler2D heat : register(s0);
sampler2D noise : register(s1);

// Without the world's heat: fire and lamps are bright and warm in colour, and the rest follows its light a little.
float Guess(float3 colour)
{
    colour *= colour;
    float light = dot(colour, float3(0.35, 0.5, 0.15));
    float fire = smoothstep(0.25, 0.9, colour.r) * saturate((colour.r - colour.b) * 2.0);
    return 0.18 + 0.22 * sqrt(light) + 0.65 * max(fire, smoothstep(0.88, 0.98, light));
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float warmth = 0.0, above = 0.0;
    float2 reach = area.zw / core.xy + stage.yz;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            float2 at = area.xy + uv * area.zw + ((float2(x, y) + 0.5) / 4.0 - 0.5) * reach;
            float3 seen = tex2D(heat, at).rgb;
            float one = lerp(Guess(seen), seen.r, stage.x);
            warmth += one;
            // A flame only has its red, which no ground comes near.
            above += max(seen.g * stage.x, one - 0.6);
        }
    }
    warmth /= 16.0;
    above /= 16.0;
    // Each column has an amplifier of its own, which strays until the shutter evens them out again.
    float2 cell = uv * core.xy / 256.0;
    float each = tex2D(noise, cell + random.xy).r - 0.5;
    float column = tex2D(noise, float2(cell.x, 0.31)).g - 0.5;
    float fixed_ = tex2D(noise, cell * 0.93 + 0.17).b - 0.5;
    warmth += core.z * (0.10 * each + core.w * (0.075 * column + 0.05 * fixed_));
    return float4(warmth, above, 0.0, warmth);
}

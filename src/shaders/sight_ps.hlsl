// ps_2_a
// What a thermal sight's electronics lay over its picture: the reticle, white with a dark edge, and the black round its little screen.
float4 phosphor : register(c5); // what white is seen as
float4 stage : register(c13);   // 1 for the Soviet sight's, one pixel in the screen's height, how much of it is seen

float Segment(float2 p, float2 from, float2 to)
{
    float2 along = to - from;
    float2 off = p - from - along * saturate(dot(p - from, along) / dot(along, along));
    return length(off);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    // From where the gun points, in the screen's height.
    float2 p = (uv - 0.5) * float2(4.0 / 3.0, 1.0);
    float2 side = float2(abs(p.x), p.y);
    float level = Segment(side, float2(0.10, 0.0), float2(0.46, 0.0));

    // NATO's: a cross open in the middle round a dot, with a mark for every fifth of its arms.
    float marks = max(abs(frac(side.x / 0.09 + 0.5) - 0.5) * 0.09, max(abs(p.y) - 0.013, abs(side.x - 0.28) - 0.13));
    float cross_ = min(min(level, marks), min(Segment(p, float2(0.0, 0.07), float2(0.0, 0.40)), Segment(p, float2(0.0, -0.07), float2(0.0, -0.20))));
    cross_ = min(cross_, length(p));

    // The Soviet one's: the point of a chevron, two more under it for farther off, and a bar at each side.
    float peaks = min(Segment(side, float2(0.0, 0.0), float2(0.045, 0.06)),
                      min(Segment(side, float2(0.0, 0.13), float2(0.028, 0.167)), Segment(side, float2(0.0, 0.23), float2(0.021, 0.258))));
    float chevron = min(peaks, Segment(side, float2(0.17, 0.0), float2(0.46, 0.0)));

    float away = lerp(cross_, chevron, stage.x);
    float wide = max(0.0035, 0.55 * stage.y);
    float light = 1.0 - smoothstep(wide, wide + stage.y, away);
    float dark = 0.75 * (1.0 - smoothstep(2.0 * wide, 2.0 * wide + 2.0 * stage.y, away));
    // The rounded edge of the screen, past which it is black.
    float2 rim = abs(uv - 0.5) * float2(4.0 / 3.0, 1.0) - float2(0.6067, 0.44);
    float black = smoothstep(0.035, 0.035 + 2.0 * stage.y, length(max(rim, 0.0)));
    float cover = max(max(light, dark), black);
    return float4(phosphor.rgb * light * (1.0 - black) * 0.95 / max(cover, 0.001), cover);
}

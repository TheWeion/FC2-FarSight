// ps_2_a
// What a sight lays over its picture: the reticle's light in green, and in blue what it covers, for a thermal one's with a dark edge
// round that. Over the whole of its little screen, which is 4 to 3.
float4 stage : register(c13); // whose: 0 the AN/PAS-23's, 1 the Katran-2's, 2 the AN/PVS-17B's, 3 the 1PN93-1's; one pixel in the
                              // screen's height; how bright a lit one is

float Segment(float2 p, float2 from, float2 to)
{
    float2 along = to - from;
    float2 off = p - from - along * saturate(dot(p - from, along) / dot(along, along));
    return length(off);
}

// The point of a chevron, its foot so far down and to the sides.
float Peak(float2 side, float top, float2 foot) { return Segment(side, float2(0.0, top), float2(foot.x, top + foot.y)); }

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    // From where the gun points, in the screen's height.
    float2 p = (uv - 0.5) * float2(4.0 / 3.0, 1.0);
    float2 side = float2(abs(p.x), p.y);

    // A cross of four strokes, open in the middle.
    float2 both = float2(max(side.x, abs(p.y)), min(side.x, abs(p.y)));
    float cross_ = Segment(both, float2(0.06, 0.0), float2(0.22, 0.0));

    // The point of a chevron, two more under it for farther off, and a bar at each side.
    float peaks = min(Peak(side, 0.0, float2(0.045, 0.06)), min(Peak(side, 0.13, float2(0.028, 0.037)), Peak(side, 0.23, float2(0.021, 0.028))));
    float bars = min(peaks, Segment(side, float2(0.17, 0.0), float2(0.52, 0.0)));

    // For 400, 600, 800 and 1000 metres; beside them marks at 2.5 and 5 mils, and beside the first at 10, 15 and 20, the farther the
    // taller. A mil is 0.02 of the screen's height, twice what it is in the real one's, whose picture is larger.
    static const float kMil = 0.02;
    static const float2 kFoot = float2(1.2, 1.7) * kMil;
    float points = min(min(Peak(side, 0.0, kFoot), Peak(side, 2.8 * kMil, kFoot)), min(Peak(side, 7.6 * kMil, kFoot), Peak(side, 14.6 * kMil, kFoot)));
    float mils = side.x / kMil;
    float2 at = float2(clamp(round(mils / 2.5), 1.0, 2.0) * 2.5, clamp(round(mils / 5.0), 1.0, 4.0) * 5.0);
    float first = abs(mils - at.x) < abs(mils - at.y) ? at.x : at.y;
    points = min(points, Segment(side, float2(first, 0.0) * kMil, float2(first, 1.25 + first / 8.0) * kMil));
    float under = min(abs(p.y - 3.55 * kMil), min(abs(p.y - 8.35 * kMil), abs(p.y - 15.35 * kMil)));
    points = min(points, length(float2(side.x - at.x * kMil, max(under - 0.75 * kMil, 0.0))));

    float wide = max(0.0035, 0.55 * stage.y);
    if (stage.x > 1.5) {
        // Lit by a diode: only as wide as it has to be, to be seen.
        float away = stage.x > 2.5 ? points : length(p) - max(0.007, 1.5 * stage.y);
        wide = stage.x > 2.5 ? max(0.0025, 0.5 * stage.y) : 0.0;
        float lit = 1.0 - smoothstep(wide, wide + stage.y, away);
        return float4(0.0, lit * stage.z, 0.85 * lit, 1.0);
    }
    float far = stage.x > 0.5 ? bars : cross_;
    float light = 1.0 - smoothstep(wide, wide + stage.y, far);
    float dark = 0.75 * (1.0 - smoothstep(2.0 * wide, 2.0 * wide + 2.0 * stage.y, far));
    return float4(0.0, light, max(light, dark), 1.0);
}

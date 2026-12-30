// ps_2_a
// A sight's marks over a thermal picture: white with a dark edge, so that they are read on hot and cold alike. Their own
// black is lost on a cold sky, and glass shows a thermal eye nothing of them.
float4 screen : register(c0); // width over height, one pixel in heights
sampler2D marks : register(s0); // as Aiming Overhaul drew them, over nothing

// A hairline covers a third of its pixels; a lit mark adds more light than it covers.
float At(float2 uv)
{
    float4 seen = tex2D(marks, uv);
    return saturate(2.5 * max(seen.a, max(seen.r, max(seen.g, seen.b))) - 0.1);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    // In lines of a picture 1080 high, and never less than a pixel.
    float2 one = max(screen.y, 1.0 / 1080.0) / float2(screen.x, 1.0);
    float2 round_[8] = {float2(1, 0), float2(0, 1), float2(-1, 0), float2(0, -1),
                        float2(0.7, 0.7), float2(-0.7, 0.7), float2(0.7, -0.7), float2(-0.7, -0.7)};
    float mark = At(uv);
    float edge = mark;
    for (int i = 0; i < 8; i++) {
        mark = max(mark, 0.75 * At(uv + round_[i] * 0.6 * one));
        edge = max(edge, At(uv + round_[i] * 2.0 * one));
    }
    float cover = max(mark, 0.8 * edge);
    return float4((0.95 * mark / max(cover, 0.001)).xxx, cover);
}

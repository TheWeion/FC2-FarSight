// ps_3_0
// A hot spot on a thing's own surface: a barrel, an engine, an exhaust. A capsule in pixels of the screen; the clip
// planes keep it to the depth it lies at.
float4 ends : register(c0); // from, where it is hottest, to, where it is as cold as the rest
float4 spot : register(c1); // radius at each end, heat, the ground's

float4 main(float2 pixel : VPOS) : COLOR
{
    float2 along = ends.zw - ends.xy;
    float2 from = pixel - ends.xy;
    float at = saturate(dot(from, along) / max(dot(along, along), 0.001));
    float2 off = (from - along * at) / lerp(spot.x, spot.y, at);
    float heat = spot.z * (1.0 - at * at) * exp(-dot(off, off));
    return float4(heat, saturate(heat - spot.w), 0.0, 1.0);
}

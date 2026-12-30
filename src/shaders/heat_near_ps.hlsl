// ps_3_0
// The first person's arms and gun. Their colour is not drawn yet, and by night it would say little, so the relief comes
// from their shape: bare metal shows the cold sky where it looks up, and gives off less the more it is seen from the side.
float4 pixels : register(c0); // a pixel to the view's -1 to 1: by, then plus
float4 lens : register(c1);   // depth to metres ahead, and one over how much the view magnifies across and up
float4 up : register(c2);     // the sky's way as the eye has it, level
float4 from : register(c3);   // the barrel's hot end as the eye has it, radius
float4 to : register(c4);     // the end where it is as cold as the rest, heat
float4 grain : register(c5);  // one over the depth's size, how far to look beside in pixels, warmth over the ground's
sampler2D depth : register(s0);

float3 At(float2 pixel)
{
    float ahead = lens.y / (tex2Dlod(depth, float4((pixel + 0.5) * grain.xy, 0.0, 0.0)).r - lens.x);
    return float3((pixel * pixels.xy + pixels.zw) * lens.zw * ahead, ahead);
}

float4 main(float2 pixel : VPOS) : COLOR
{
    float3 here = At(pixel);
    float3 left = here - At(pixel - float2(grain.z, 0.0)), right = At(pixel + float2(grain.z, 0.0)) - here;
    float3 above = here - At(pixel - float2(0.0, grain.z)), below = At(pixel + float2(0.0, grain.z)) - here;
    // Of both sides the one that lies on the same surface.
    float3 across = abs(left.z) < abs(right.z) ? left : right;
    float3 down = abs(above.z) < abs(below.z) ? above : below;
    float3 normal = normalize(cross(across, down));
    float facing = dot(normal, normalize(here));
    normal *= facing > 0.0 ? -1.0 : 1.0;
    // Dark along the edge of whatever stands before something farther.
    float edge = max(max(-left.z, right.z), max(-above.z, below.z));
    float relief = 0.10 * (abs(facing) - 0.65) - 0.04 * dot(normal, up.xyz) - 0.06 * smoothstep(0.012, 0.05, edge);

    float3 along = to.xyz - from.xyz;
    float back = saturate(dot(here - from.xyz, along) / max(dot(along, along), 0.0001));
    float3 off = (here - from.xyz - along * back) / from.w;
    float hot = (1.0 - up.w) * to.w * (1.0 - back * back) * exp(-dot(off, off));
    return float4(saturate(up.w + hot + relief), saturate(grain.w + hot), 0.0, 1.0);
}

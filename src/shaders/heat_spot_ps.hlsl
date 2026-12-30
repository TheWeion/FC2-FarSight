// ps_3_0
// A hot spot on a thing's own surface: a barrel, an engine, an exhaust. How far each pixel's surface is from it is told by the
// depth of what may be hot, laid by itself before, as the scene's own cannot be read.
float4 pixels : register(c0); // a pixel to the view's -1 to 1: by, then plus
float4 ahead_ : register(c1); // depth to metres ahead, and one over how much the view magnifies across and up
float4 from : register(c2);   // where it is hottest, as the eye has it, radius
float4 to : register(c3);     // where it is as cold as the rest, heat
float4 inward : register(c4); // the way in which it reaches less far, 1 + its length squared times; the ground's
float4 size : register(c5);   // one over the depth's
sampler2D depth : register(s1);

float4 main(float2 pixel : VPOS) : COLOR
{
    float far_ = ahead_.y / (tex2Dlod(depth, float4((pixel + 0.5) * size.xy, 0.0, 0.0)).r - ahead_.x);
    float3 here = float3((pixel * pixels.xy + pixels.zw) * ahead_.zw * far_, far_);
    float3 along = to.xyz - from.xyz;
    float at = saturate(dot(here - from.xyz, along) / max(dot(along, along), 0.0001));
    float3 off = here - from.xyz - along * at;
    off += inward.xyz * max(dot(off, inward.xyz), 0.0);
    off /= from.w;
    // Of what there is between the ground's warmth and the hottest, so that it is seen under the noon sun too, and nothing where it ends.
    float heat = to.w * (1.0 - at * at) * exp(-dot(off, off));
    float over = (1.0 - inward.w) * heat;
    return float4(inward.w * saturate(4.0 * heat) + over, over, 0.0, 1.0);
}

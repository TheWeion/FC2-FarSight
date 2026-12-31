// ps_2_a
// All that lies before the wearer: the world's heat; over it the first person's arms and gun, nearer than anything; and
// in a scope's lens the world it magnifies, without them. The gun's colour is not drawn yet when its heat is, and by night
// it would say little, so its relief comes from its shape: bare metal shows the cold sky where it looks up, and gives off
// less the more it is seen from the side.
float4 pixels : register(c0); // a pixel to the view's -1 to 1: by, then plus
float4 ahead_ : register(c1); // depth to metres ahead, and one over how much the view magnifies across and up
float4 up : register(c2);     // the sky's way as the eye has it, the ground's level
float4 from : register(c3);   // the barrel's hot end as the eye has it, radius
float4 to : register(c4);     // the end where it is as cold as the rest, heat
float4 grain : register(c5);  // the picture's size, how far to look beside in pixels, 1 where there is a gun or an arm
float4 lens : register(c6);   // its middle, its radius in heights, the picture's width over its height
float4 look : register(c7);   // where in the picture its middle looks, how far its rim is pulled in, 1 where `around` is there
sampler2D world : register(s0);
sampler2D depth : register(s1);
sampler2D mask : register(s2);   // the arms' and the gun's level, warmth over the ground's, 1 on what has the hot barrel, 0 under blood
sampler2D around : register(s3); // the world as it is seen past a scope, not magnified

float3 At(float2 pixel)
{
    float far_ = ahead_.y / (tex2D(depth, (pixel + 0.5) / grain.xy).r - ahead_.x);
    return float3((pixel * pixels.xy + pixels.zw) * ahead_.zw * far_, far_);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 pixel = uv * grain.xy - 0.5;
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

    float4 thing = tex2D(mask, uv);
    float3 along = to.xyz - from.xyz;
    float back = saturate(dot(here - from.xyz, along) / max(dot(along, along), 0.0001));
    float3 off = (here - from.xyz - along * back) / from.w;
    float hot = (1.0 - thing.r) * thing.b * to.w * (1.0 - back * back) * exp(-dot(off, off));
    float2 near_ = lerp(float2(1.0, 1.0 - up.w), saturate(float2(thing.r + hot + relief, thing.g + hot)), thing.a);

    // The glass shows the rim of its view from nearer the middle, as Aiming Overhaul draws it.
    float2 place = (uv - lens.xy) * float2(lens.w, 1.0) / lens.z;
    float rim = dot(place, place);
    bool through = rim < 1.0;
    float2 seen = through ? look.xy + place / (1.0 + look.z * rim) * lens.z / float2(lens.w, 1.0) : uv;
    float2 heat = tex2D(world, seen).rg;
    heat = !through && look.w > 0.5 ? tex2D(around, uv).rg : heat;
    bool held = !through && grain.w * (1.0 - tex2D(depth, uv).r) > 0.0;
    return float4(held ? near_ : heat, 0.0, 1.0);
}

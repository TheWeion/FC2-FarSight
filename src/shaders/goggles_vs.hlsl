// vs_2_0
// The rear of a pair turned about the middle of its glass, as art/wearer.py's moved() has it: x right, y forward, z up, in millimetres.
float4 glass : register(c0);  // y and z of its middle from the eye
float4 turn : register(c1);   // cosine and sine
float4 lens : register(c2);   // the picture's half width and half height at one unit, nearest and farthest

struct Out {
    float4 place : POSITION;
    float4 shade : COLOR0;
    float3 normal : TEXCOORD0;
    float3 at : TEXCOORD1;
};

Out main(float4 place : POSITION, float4 normal : NORMAL, float4 shade : COLOR0)
{
    float3 p = place.xyz / 50.0;
    p.yz = float2(p.y * turn.x - p.z * turn.y, p.y * turn.y + p.z * turn.x) + glass.xy;
    float3 n = normal.xyz * 2.0 - 1.0;
    n.yz = float2(n.y * turn.x - n.z * turn.y, n.y * turn.y + n.z * turn.x);
    Out o;
    o.place = float4(p.x / lens.x, p.z / lens.y, (p.y - lens.z) * lens.w / (lens.w - lens.z), p.y);
    o.shade = shade;
    o.normal = n;
    o.at = p;
    return o;
}

// vs_3_0
// The whole picture at the farthest depth, so that a depth test tells the sky from everything else.
float4 main(float4 at : POSITION) : POSITION { return float4(at.xy, 1.0, 1.0); }

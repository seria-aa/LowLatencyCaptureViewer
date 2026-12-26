// Both inputs are full-range PQ RGB, not linear or tone-mapped SDR.
Texture2D<float4> midpoint : register(t0);
Texture2D<float4> current : register(t1);
Texture2D<float> sourceY : register(t2);
Texture2D<float2> sourceUV : register(t3);
RWTexture2D<float> luma : register(u0);
RWTexture2D<float2> chroma : register(u1);

float Y(float3 v) { return dot(v,float3(0.2627,0.6780,0.0593)); }
float2 C(float3 v) { return (v.br-Y(v))/float2(1.8814,1.4746); }

// Recover low bits and avoid filtering 4:2:0 twice where the model left
// the current sample unchanged. A moving intermediate object can differ
// from BOTH endpoints, so endpoint equality alone is never sufficient.
float distance8(uint2 p,float3 v) {
    float3 d=abs(v-current[p].rgb);
    return 255*max(d.r,max(d.g,d.b));
}

[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w,h;
    midpoint.GetDimensions(w,h);
    uint2 p=tid.xy*2;
    if(p.x>=w || p.y>=h) return;
    uint2 q=p+uint2(1,0), r=p+uint2(0,1), s=p+1;
    float3 a=midpoint[p].rgb, b=midpoint[q].rgb, c=midpoint[r].rgb, d=midpoint[s].rgb;
    float4 delta=float4(distance8(p,a),distance8(q,b),distance8(r,c),distance8(s,d));
    float4 motion=smoothstep(1.0,4.0,delta);
    float4 base=float4(sourceY[p],sourceY[q],sourceY[r],sourceY[s])*(65535.0/64);
    float4 codes=round(lerp(base,64+876*float4(Y(a),Y(b),Y(c),Y(d)),motion))*(64.0/65535);
    luma[p]=codes.x;
    luma[q]=codes.y;
    luma[r]=codes.z;
    luma[s]=codes.w;
    // Preserve the model's chroma change rather than cross-fading an
    // already filtered sample into the original. Fade the correction out
    // on real motion, where the current endpoint is no longer a reference.
    float2 cbcr=C(a), reference=C(current[p].rgb);
#ifdef LEFT_CENTER
    cbcr=(cbcr+C(c))*0.5;
    reference=(reference+C(current[r].rgb))*0.5;
#endif
    float change=max(max(delta.x,delta.y),max(delta.z,delta.w));
    float2 uv=sourceUV[tid.xy]*(65535.0/64);
    float2 correction=uv-(512+896*reference);
    float2 packed=512+896*cbcr+(1-smoothstep(4.0,12.0,change))*correction;
    chroma[tid.xy]=round(clamp(packed,64,960))*(64.0/65535);
}

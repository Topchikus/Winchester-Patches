sampler2D frame : register(s0);
float4 lens : register(c0);
float4 tone : register(c1);
float4 main(float2 uv:TEXCOORD0):COLOR0 {
    float2 x=float2(lens.x,0), y=float2(0,lens.y);
    float4 source=tex2D(frame,uv);
    float3 around=(tex2D(frame,uv+x).rgb+tex2D(frame,uv-x).rgb+
                   tex2D(frame,uv+y).rgb+tex2D(frame,uv-y).rgb)*.25;
    float3 c=source.rgb+clamp(source.rgb-around,-.12,.12)*lens.z;
    c=(c-.5)*tone.x+.5+lens.w;
    c=lerp(dot(c,float3(.2126,.7152,.0722)),c,tone.y);
    c+=tone.z*float3(1,.18,-1);
    float2 p=uv*2-1;
    c*=1-smoothstep(.2,2,dot(p,p))*tone.w;
    return float4(saturate(c),source.a);
}

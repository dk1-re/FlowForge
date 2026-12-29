// Low-cost contact occlusion on the horizontal flags and their brass inlays.
// Vectors contain a world-space XY position and distance above the surface.
// Z=1e4 is the sentinel for an absent performer. No extra translucent pass.
float3 result = Pigment.rgb;
[branch] if (abs(At.z) < 0.5)
{
    float3 heels[4] = {HeelAL,HeelAR,HeelBL,HeelBR};
    float3 toes[4] = {ToeAL,ToeAR,ToeBL,ToeBR};
    float shade=0;
    [unroll] for(int actor=0; actor<2; ++actor)
    {
        int j=actor*2;
        float2 pelvis=.25*(heels[j].xy+heels[j+1].xy+toes[j].xy+toes[j+1].xy);
        float2 delta=At.xy-pelvis;
        [branch] if(heels[j].z<300 && dot(delta,delta)<11664)
        {
            float penumbra=.245*exp2(-dot(delta,delta)*.00125);
            float contact=0;
            [unroll] for(int i=0;i<2;++i)
            {
                float3 h=heels[j+i], t=toes[j+i];
                float2 along=t.xy-h.xy;
                float2 v=At.xy-h.xy;
                float u=saturate(dot(v,along)/max(dot(along,along),.0001));
                float2 q=v-along*u;
                float gap=max(0,lerp(h.z,t.z,u));
                float r=dot(q,q);
                float size=5.6+.45*gap;
                float fill=exp2(-gap*.14);
                contact+=fill*(.75*exp2(-r/(size*size))+.26*exp2(-r/(5.4*size*size)));
            }
            shade+=1.-(1.-penumbra)*(1.-min(contact,.88));
        }
    }
    result *= 1.-min(shade,.91)*float3(1.,.99,.96);
}
return result;

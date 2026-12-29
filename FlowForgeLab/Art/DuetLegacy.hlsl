// Hand-painted albedo is already shaded. Keep its dark shapes and lift grazing
// edges with the gallery skylight. N and ToViewer are both world-space.
float3 n = normalize(N);
float3 v = normalize(ToViewer);
n *= (dot(n,v) >= 0) ? 1 : -1;
float3 key = normalize(float3(-0.30,0.58,0.82));
float d = dot(key,n);
float diffuse = 0.72 + 0.17*smoothstep(-0.30,-0.06,d)+0.13*smoothstep(0.18,0.83,d);
float3 l = lerp(float3(.83,.87,1.),float3(1.02,.99,.92),saturate(d*.65+.6));
float3 base = max(Albedo,0);
float gs = saturate(1-abs(dot(n,v)));
float3 sky = lerp(float3(.42,.75,1.),float3(1.,.73,.40),saturate(n.y*1.7+.3));
float halo = smoothstep(.48,.92,gs) * (0.025+0.10*saturate(n.z+.18));
float3 ink = base * diffuse*l;
if (Region==0)
{
    float lambert = dot(n,normalize(float3(-.22,.61,.77)));
    float softness=smoothstep(-.45,.32,lambert);
    float edge=1.-.19*smoothstep(.53,.97,gs);
    float3 peach=lerp(float3(.81,.65,.65),float3(1.,.95,.91),softness);
    float shade=lerp(.9,1.,smoothstep(-.48,.14,n.z));
    return base*peach*shade*edge;
}
if (Region==3)
{
    float3 flesh=lerp(float3(.69,.53,.55),float3(1.,.95,.91),smoothstep(-.36,.055,d));
    float edge=1.-.2*smoothstep(.55,.94,gs);
    return base*flesh*edge*(.88+.12*saturate(d+.21))+halo*sky*.25;
}
if (Region == 1) {
    float ribbon = pow(saturate(1-abs(n.z-.27)*2.8),3);
    return ink * 1.09 + halo*sky*.72 + ribbon*(.012+.11*base);
}
if (Region == 4 || Region == 5) {
    float s = pow(saturate(dot(n,normalize(v+key))),28);
    return ink*1.21 + (.11*gs*gs + s*.55)*sky;
}
return ink*(1.-.17*smoothstep(.64,.98,gs)) + halo*sky*.42;

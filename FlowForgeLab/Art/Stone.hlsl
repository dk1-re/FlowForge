// World-position mottling stays aligned across bevels and adjacent sections.
float3 p = At * 0.063;
float3 q = frac(floor(p * 3.4) * float3(.1031,.103,.0973));
q += dot(q,q.yzx+33.33);
float grain = frac((q.x+q.y)*q.z);
float lamina = sin(p.z*.27 + p.y*.2 + sin(p.x+.7*sin(p.y*2.1))*.66 + .13*sin(3*p.z));
return Paint.rgb * (.95 + .14*grain + .055*lamina);

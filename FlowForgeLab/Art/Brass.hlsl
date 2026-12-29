float w = dot(At, float3(.0042,.021,.84));
return Paint.rgb * (.96 + .026*sin(w) + .025*sin(w*5.6));

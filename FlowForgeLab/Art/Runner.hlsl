float rim=pow(1-saturate(dot(Surface, TowardEye)),3);
return Paint.rgb*(.92+.08*Surface.z) + float3(.38,.58,.8)*rim;

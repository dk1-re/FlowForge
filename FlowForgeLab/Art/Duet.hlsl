// 1.7 | The gallery key is a real directional light. Keep the cool fill
// present when the key is switched off. Inputs and output are linear HDR.
float3 n = normalize(N);
float3 v = normalize(ToViewer);
n *= dot(n,v) < 0.0 ? -1.0 : 1.0;
float3 L = normalize(SunDir);
float3 H = (v+L)*rsqrt(max(dot(v+L,v+L),.0001));
float NV = saturate(dot(n,v));
float NL = dot(n,L);
float NH = saturate(dot(n,H));
float back = saturate(-dot(v,L));
float3 base = max(Albedo,0.);
float power = max(Radiance.r,max(Radiance.g,Radiance.b));
float3 key = lerp(float3(1.,1.,1.),Radiance/max(power,.001),.57);
float drive = saturate(power)*(1.+.17*saturate(power-1.));
// 2.2 | Geometric key visibility, before the material lobe is evaluated.
// Eye reflections and indirect fill do not disappear behind a column.
float environment=0.;
if(InkStage>=21.5 && InkDomain.x>.5 && power>.0001)
{
    float3 pp=PixelWS-float3(0.,0.,InkDomain.z);
    if(InkDomain.x>0.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone0,InkTop0,InkDomain.y));
    if(InkDomain.x>1.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone1,InkTop1,InkDomain.y));
    if(InkDomain.x>2.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone2,InkTop2,InkDomain.y));
    if(InkDomain.x>3.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone3,InkTop3,InkDomain.y));
    if(InkDomain.x>4.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone4,InkTop4,InkDomain.y));
    if(InkDomain.x>5.5) environment=max(environment,FFSolarBlocker(pp,L,InkZone5,InkTop5,InkDomain.y));
}
float aperture=1.;
[branch] if(FFPlate.x>.5)
{
    aperture=FFRailSun(FFAtlas,PixelWS,L,FFAim,FFPlate);
    if(FFPlate.z==1.) return lerp(float3(.008,.016,.061),float3(1.,.69,.25),aperture);
    if(FFPlate.z==3.) aperture=1.;
}
float solar=(1.-environment)*aperture;
drive*=solar;
float3 horizon = float3(.55,.76,1.);
float3 bounce = lerp(float3(.43,.32,.46),float3(.52,.59,.83),saturate(n.z*.63+.57));
float3 silk = float3(1.12,.94,.81);
float band = clamp(fwidth(NL)*.6,.032,.115);
float direct = smoothstep(-.104-band,-.056+band,NL);
float lift = smoothstep(.52-band,.59+band,NL);
float floorOcclusion = smoothstep(-.85,-.55,n.z);
float3 shade = bounce*lerp(.78,1.02,floorOcclusion);
float3 ramp = lerp(shade,lerp(float3(.914,.926,1.),key*1.16,.63)+.16*key*lift,direct*drive);
float3 color = base*ramp;
float side = smoothstep(.45,.94,1.-NV);
float skinFalloff = .92+.08*floorOcclusion;
float3 peach = lerp(float3(.732,.457,.53),float3(.91,.655,.67),saturate(.67+n.z*.5));
float skinLight = smoothstep(-.177-band,.054+band,NL);
float3 skin = lerp(peach*.91,float3(1.086,.988,.942),skinLight*drive)*skinFalloff;
float3 reflected = lerp(horizon,key,saturate(.5+NL*1.7));
float3 rimTint = reflected;
float rimScale = .18;

#if DUET_SLOT == 0
// 1.8 | Rotate the light into the animated head frame. Sample the two
// neighbouring signed distance fields before applying the penumbra.
// The signs of both eyes stay tied to the head, independent of the camera.
color = base*skin;
if (InkStage >= 17.5)
{
    float3 p = PixelWS-EyeOrigin;
    float3 h = float3(dot(p,HeadX),dot(p,HeadY),dot(p,HeadZ));
    float3 sunH = float3(dot(L,HeadX),dot(L,HeadY),dot(L,HeadZ));
    float3 viewH = float3(dot(v,HeadX),dot(v,HeadY),dot(v,HeadZ));
    float angle = acos(clamp(sunH.x*rsqrt(max(dot(sunH.xy,sunH.xy),.0001)),-1.,1.))*(7./3.14159265);
    float a = min(6.,floor(angle));
    float b = a+1.;
    float2 st = float2(h.y*(sunH.y<0.?-1.:1.),h.z)*.05+.5;
    st = (saturate(st)*191.+.5)/192.;
    float2 tile = float2(.25,.5);
    float2 uvA = tile*(st+float2(fmod(a,4.),floor(a*.25)));
    float2 uvB = tile*(st+float2(fmod(b,4.),floor(b*.25)));
    float dA = Texture2DSampleLevel(FaceField,FaceFieldSampler,uvA,0.).r;
    float dB = Texture2DSampleLevel(FaceField,FaceFieldSampler,uvB,0.).r;
    float sdf = (lerp(dA,dB,angle-a)*255.-128.)/21.;
    float roll = sunH.z*(1.55+.36*clamp(h.z,-6.,3.));
    float dist = sdf+roll;
    float feather = clamp(.092+.63*fwidth(dist),.092,.48);
    float light = smoothstep(-feather,feather,dist)*drive;
    // No triangle facets on the cheek. Use a slightly warmer terminator.
    float skinHeight = smoothstep(-8.,2.,h.z);
    float3 shadowHue = lerp(float3(.78,.507,.543),float3(.893,.648,.701),skinHeight);
    shadowHue *= .87+.13*min(drive,1.);
    float3 tint = lerp(shadowHue,float3(1.074,.968,.924)*lerp(1.,key,.17),light);
    tint += float3(.087,.018,.007)*(1.-smoothstep(0.,.68,abs(dist)))*drive;
    float mask = dot(step(.5,Feature),float3(1.,2.,4.));
    if (mask==1.)
    {
        float2 blushCoord = (float2(abs(h.y),h.z)-float2(4.,-2.06))/float2(2.23,1.07);
        float blush = exp2(-dot(blushCoord,blushCoord)*1.4);
        color = base*tint*lerp(float3(1.,1.,1.),float3(1.04,.87,.9),blush);
        // Soft contour under the nose and outer cheeks, even in flat front light.
        float2 under = (h.yz-float2(-sunH.y*.24,DUET_ASTRA?-3.06:-2.77))/float2(.40,.27);
        float shadowTip = exp2(-dot(under,under))*smoothstep(3.9,5.3,h.x);
        float oval = smoothstep(4.2,8.6,abs(h.y))*.04+smoothstep(4.9,8.1,-h.z)*.035;
        color *= 1.-.065*side-oval;
        color *= 1.-shadowTip*float3(.036,.092,.092);
        float2 nose = (h.yz-float2(0.,DUET_ASTRA?-2.57:-2.29))/float2(.28,.215);
        color += float3(.15,.116,.089)*exp2(-dot(nose,nose))*smoothstep(4.9,5.78,h.x)*(.28+.72*light);
    }
    else if (mask==2. || mask==3.)
    {
        // Iris, pupil. The small light follows the projected half vector.
        float2 eye = (float2(h.y-sign(h.y)*(DUET_ASTRA?3.447:3.67),h.z+(DUET_ASTRA?.16:.09)))
                   / (DUET_ASTRA?float2(1.15,1.225):float2(1.29,1.557));
        float2 shine = eye-float2(.29*sunH.y+.21*viewH.y,.235+.19*sunH.z+.125*viewH.z);
        shine *= float2(1.,1.19);
        float width = clamp(fwidth(length(shine))*.55,.025,.139);
        float glint = 1.-smoothstep(.128-width,.128+width,length(shine));
        float edge = exp2(-8.*dot(eye-float2(.105,-.53),eye-float2(.105,-.53)));
        color = base*lerp(.94,1.23,light) + float3(.28,.045,.046)*edge;
        color += (.51+.88*drive)*glint*float3(1.,.979,.92);
    }
    else if (mask==4.) color = base*1.27+float3(.12,.072,.053)*drive;
    else if (mask==5.) color = base*lerp(float3(.764,.725,.862),float3(1.,.98,.95),light);
    else color = base*lerp(float3(.832,.726,.801),float3(1.,.94,.928),light);
}
rimScale = .055;
#elif DUET_SLOT == 3
color = base*skin;
rimScale = .161;
#elif DUET_SLOT == 1
// 1.9 | Blend the scalp direction with the authored vertical texture
// direction. Reconstruct it from derivatives rather than object yaw so the
// anisotropic lobe follows the long, deforming strands when the head tilts.
if(InkStage>=18.5)
{
    float3 up = normalize(HeadZ);
    float3 axis = up-n*dot(up,n);
    axis *= rsqrt(max(.0001,dot(axis,axis)));
    float3 fiber = ddx(CombUV.x)*ddy(PixelWS) - ddy(CombUV.x)*ddx(PixelWS);
    fiber -= n*dot(n,fiber);
    fiber *= rsqrt(max(dot(fiber,fiber),1.e-14));
    fiber *= dot(fiber,axis)<0.?-1.:1.;
    float3 strand = lerp(axis,fiber,.42*abs(dot(fiber,axis)));
    strand *= rsqrt(max(.0001,dot(strand,strand)));
    float shift = .084 + .025*sin(19.*CombUV.y+7.*CombUV.x);
    float tH = dot(strand,H);
    float s1 = tH - shift*NH;
    float s2 = tH + .175*NH;
    float broad = exp2(-42.*s1*s1);
    float narrow = exp2(-207.*s2*s2);
    float gloss = smoothstep(.08,.69,NH)*(.5+.5*direct);
    float3 highlight = DUET_ASTRA?float3(.48,1.,.806):float3(.785,.751,1.);
    float3 streak = highlight*lerp(.032,.079,gloss)*broad + key*.068*narrow*gloss;
    float fringe = .027*sin(87.*CombUV.x+23.*CombUV.y)+.009*sin(209.*CombUV.x);
    float w = clamp(fwidth(s1)*.7,.009,.074);
    float belt = 1.-smoothstep(.033-w,.033+w,abs(s1+fringe));
    streak += belt*highlight*gloss*.043;
    float3 ambient = highlight * .022 * smoothstep(.1,.69,n.z);
    color = base*ramp*1.19 + ambient + streak*drive*(.28+.72*gloss);
    color += highlight*(.012+.31*base)*smoothstep(.61,.94,broad)*gloss*drive;
    rimScale = .255;
    rimTint = lerp(reflected,highlight,.28);
}
#elif DUET_SLOT == 4 || DUET_SLOT == 5
if(InkStage>=18.5)
{
    // Saturated metal reflection, with a small hot band and soft sky
    // bounce retained in the shadow. Pearls get a wider, cool second lobe.
    float3 r = reflect(-v,n);
    float3 env = lerp(float3(.152,.115,.198),float3(.351,.52,.86),smoothstep(-.18,.12,r.z));
    float stripe = smoothstep(.5,.71,r.z)*(1.-smoothstep(.79,.873,r.z));
    float3 hot = key*drive*(1.8*pow(NH,86.)+.31*pow(NH,19.));
    if(Region==4)
    {
        float3 metal = saturate(sqrt(base+.02)*1.17);
        float brass = DUET_ASTRA?saturate((base.r-base.b+.042)*4.6):0.;
        float3 alloy = lerp(float3(1.,1.,1.),float3(1.182,.852,.384),brass);
        float3 plated = lerp(ramp,ramp*float3(1.32,1.06,.672),brass);
        color = base*plated*1.13 + metal*alloy*(.281*env+.63*stripe*silk+hot+.136*side*horizon);
    }
    else
    {
        color = base*lerp(ramp,1.,.31) + .078*env + reflected*(.225*side+.4*pow(NH,16.)*drive)+.78*hot;
    }
    rimScale = .308;
}
#else
if(InkStage>=18.5)
{
    // Soft velvet grazing response and a narrower lobe on the sleeves.
    float tag=0.;
#if DUET_SLOT == 2
    tag=dot(step(.5,Feature),float3(1.,2.,4.));
#endif
    float stockings=tag==1.?1.:0.;
    float fin=tag==2.?1.:0.;
    float satin=tag==3.||Region==6?1.:0.;
    float3 dye=saturate(sqrt(base+.028));
    float sheen=(.026+.065*stockings+.107*satin+.042*fin)*pow(NH,lerp(13.,44.,satin+fin));
    float fringe=side*(.037+.097*satin+.043*stockings);
    color=base*ramp*(1.025-.07*side)+dye*(reflected*fringe+key*drive*sheen);
    rimScale=.176+.043*satin;
}
#endif

// 2.0 | Directional rim, strongest on the silhouette facing the key. The
// separate post pass adds occlusion and screen-resolution dependent ink.
if(InkStage>=19.5)
{
    float lightSide = smoothstep(-.27,.47,NL);
    float edge = smoothstep(.53,.91,1.-NV);
    float narrowRim = smoothstep(.79,.95,1.-NV);
    float amount = (.76*edge+.24*narrowRim)*rimScale;
    color += amount*(horizon*.093 + rimTint*lightSide*drive*(.88+.76*back));
}
if(InkStage>=21.5)
{
    // Cool skylight in the penumbra. Keep chroma in the dark costume.
    color *= lerp(float3(1.,1.,1.),float3(.738,.828,.995),environment);
    color += environment*(1.-environment)*(.12*base+.018)*float3(1.,.51,.34);
}
// 2.8  Keep the sun's authored face term independent of each spot.
// Only the individual light contribution is attenuated by its depth test.
[branch] if(FFEmit.x>0. || FFEmit.y>0. || FFEmit.z>=4.)
{
    float3 head=float3(0.,0.,1.);
    float eyePart=0.,finish=0.;
#if DUET_SLOT == 0
    head=normalize(HeadX);
    float kind=dot(step(.5,Feature),float3(1.,2.,4.));
    eyePart=kind==2.||kind==3.?1.:0.;
#elif DUET_SLOT == 1
    head=normalize(HeadZ);
#elif DUET_SLOT == 2
    finish=dot(step(.5,Feature),float3(1.,2.,4.))==3.?1.:0.;
#endif
    float3 lamp=FFCharacterLamps(FFTable,FFAtlas,FFEmit,PixelWS,n,v,base,head,DUET_SLOT,eyePart,finish);
    float night=FFEmit.y;
    float3 iris=lerp(float3(.38,.5,.91),float3(.75,.78,.94),eyePart);
    color*=lerp(float3(1.,1.,1.),iris,night);
    color+=night*rimScale*float3(.116,.215,.55)*side*saturate(n.z+.57);
    color+=lamp;
    if(FFEmit.z==4. || FFEmit.z==5.) return lamp;
}
return max(0.,color);

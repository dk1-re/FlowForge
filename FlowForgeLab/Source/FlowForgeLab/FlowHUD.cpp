#include "FlowStage.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"

void AFlowHUD::DrawHUD()
{
    Super::DrawHUD();
    if(!Canvas || !GEngine) return;
    if(!IsValid(Preview))
    {
        for(TActorIterator<AFlowStage> It(GetWorld());It;++It){ Preview=*It;break; }
    }
    if(!IsValid(Preview)) return;

    const float W=Canvas->SizeX, H=Canvas->SizeY;
    const float K=FMath::Max(.42f,FMath::Min(W/1360.f,H/765.f));
    UFont* Font=GEngine->GetMediumFont();
    auto Text=[&](FString Line,float X,float Y,FLinearColor Color,float Scale)
    {
        DrawText(Line,Color,X*K,Y*K,Font,Scale*K);
    };
    auto Box=[&](float X,float Y,float Bw,float Bh,const FLinearColor& Color)
    {
        DrawRect(Color,X*K,Y*K,Bw*K,Bh*K);
    };
    const FLinearColor Panel(.004f,.008f,.015f,.88f), White(.97f,.985f,1.f), Dim(.55f,.67f,.76f);
    const FLinearColor Accent=Preview->IsActive()?FLinearColor(.075f,.86f,.65f):FLinearColor(1.f,.5f,.16f);
    const int32 Id=Preview->Page();
    if(Id>=6 && Preview->Mist())
    {
        const auto* M=Preview->Mist();
        const auto& Q=M->Performance;
        const TCHAR* Chapter[]={TEXT("Ellen & Astra"),TEXT("Running study"),TEXT("Moving light"),
            TEXT("World anchor"),TEXT("Occluders"),TEXT("Chromatic wake")};
        const TCHAR* Route[]={TEXT("Clean plate"),TEXT("Screen  /  original"),TEXT("Screen  /  stencil"),TEXT("World  /  2.5D")};
        const TCHAR* Filter[]={TEXT("Bilateral"),TEXT("History"),TEXT("Reject"),TEXT("Clamp"),TEXT("Adaptive")};
        const FLinearColor Saffron(1,.55f,.18f);
        if(Preview->ShowLegend())
        {
            const TCHAR* Ink[]={TEXT("1.6.1   /   Original"),TEXT("1.7   /   Toon ramp"),
                TEXT("1.8   /   Face SDF"),TEXT("1.9   /   Materials"),TEXT("2.0   /   Self shadow"),
                TEXT("2.1   /   Local pass"),TEXT("2.2   /   Cast shadows"),TEXT("2.3   /   Temporal"),
                TEXT("2.4   /   Shared light"),TEXT("2.5   /   RHI study"),TEXT("2.6   /   Fog resolve"),
                TEXT("2.7   /   Screen shadows"),TEXT("2.8   /   Pendants"),TEXT("2.9   /   Tiled lighting"),
                TEXT("3.0   /   Shadow budget")};
            const TCHAR* Pass[]={TEXT(""),TEXT("Shadow map"),TEXT("Ink"),TEXT("Visible stencil"),
                TEXT("Environment"),TEXT("Mutual shadow"),TEXT("Cast / self / scene"),TEXT("Confidence"),
                TEXT("Raw taps"),TEXT("Skinned motion"),TEXT("Reconstruction")};
            Box(26,27,303,118,Panel);
            Box(26,27,3,118,Saffron);
            const bool Running=Preview->InMistRun();
            if(Running)
                Text(FString::Printf(TEXT("FLOWFORGE    /    MIST RUN      %.2fx"),Preview->PlaybackSpeed()),47,36,Saffron,.94f);
            else Text(FString::Printf(TEXT("FLOWFORGE    /    3.0     +   0%d     %.2fx"),Id-5,Preview->PlaybackSpeed()),47,36,Saffron,.94f);
            Text(Running?TEXT("Ellen & Astra"):Chapter[Id-6],46,56,White,1.56f);
            const TCHAR* PathLabel=Running && Preview->Path()==3?TEXT("Volume wake"):Route[Preview->Path()];
            Text(FString::Printf(TEXT("%s    /    %s"),PathLabel,
                Preview->Path()==3 ? *Preview->ViewName() : TEXT("A / B")),47,93,Dim,.96f);
            const TCHAR* Style=Preview->InkDisplay()?Pass[Preview->InkDisplay()]:Ink[FMath::Clamp(Preview->CharacterVersion()-16,0,int32(UE_ARRAY_COUNT(Ink))-1)];
            if(Running && Preview->Path()==3 && Preview->GetPortrait())
            {
                const auto& L=M->Look;
                Text(FString::Printf(TEXT("Trail %s    /    Beam %s    /    Mist %s"),
                    L.WakeOpacity>0.f?TEXT("on"):TEXT("off"),
                    Preview->GetPortrait()->bLitFog?TEXT("on"):TEXT("off"),
                    L.Extinction>0.f?TEXT("on"):TEXT("off")),47,116,Saffron,.96f);
            }
            else Text(FString::Printf(TEXT("%s%s"),Style,Preview->OrbitLight()?TEXT("   /   Orbit"):TEXT("")),47,116,Saffron,1.f);
            if(Preview->TapeMode())
            {
                const TCHAR* Label=Preview->TapeMode()==1 ? TEXT("Recording   /   F5 to save") :
                    Preview->TapeMode()==2 ? TEXT("Replay   /   R to reset") :
                    Preview->TapeMode()==3 ? TEXT("Saved   /   F6 to play") : TEXT("Input stream unavailable");
                Box(26,149,303,36,Panel);
                Text(Label,47,153,Saffron,1.06f);
            }
            const float Bottom=H/K-104;
            Box(26,Bottom,925,83,Panel);
            if(Running && !Preview->IsExploring())
                Text(TEXT("A   Colour trails      S   Beams in fog      D   Fog bank      X   Camera      Z   Speed      P   Pause      R   Restart"),45,Bottom+6,White,1.01f);
            else Text(TEXT("Y   2.4 / 3.0     J   Version     U   Masks     O   Filter     I   Sun orbit     [  ]   Sun     X   Camera     Z   Slow     P   Pause"),45,Bottom+6,White,1.01f);
            Text(TEXT("1 - 6   Scenes      V   Fog path      Space   Mist      B   Debug      L   Light      K   Shadow      T   History      Q   Quality"),45,Bottom+31,Dim,.97f);
            Text(Preview->IsExploring() ? TEXT("WASD   Move      Mouse   Look      E / C   Height      Shift   Fast      F   Back      H   Hide      Esc   Quit") :
                TEXT("Arrows   Orbit      F   Camera      G   GPU      F7   Pillars      F8   Cast      Tab   Fluid lab      H   Hide      Esc   Quit"),
                45,Bottom+54,Dim,.97f);
        }
        if(const UFlowPortraitComponent* Rig=Preview->GetPortrait())
        {
            const int32 Mode=Rig->LightingDebug;
            if(Preview->ShowLegend() && Rig->Stage>=27)
            {
                const float Bottom=H/K-140;
                Box(26,Bottom,925,32,Panel);
                Text(TEXT("7   Day / night      8   Light views      9   Shadow policy      0   Budget     ,   Light list     .   Air cache     R   Restart"),
                    45,Bottom+5,Saffron,.98f);
            }
            if((Mode==9 || Preview->ShowStats()) && Rig->Stage>=27)
            {
                const FFlowPortraitCounter Readings=Rig->GetPortraitStats();
                const float Left=Preview->ShowStats()?W/K-357:36.f;
                const float Top=Preview->ShowStats()?548.f:H/K-(Preview->ShowLegend()?270.f:158.f);
                const float Width=Preview->ShowStats()?331.f:522.f;
                const TCHAR* Strategy[]={TEXT("Every frame"),TEXT("Rotate"),TEXT("Screen"),TEXT("Portrait")};
                const TCHAR* Tile[]={TEXT("Direct"),TEXT("CPU 16"),TEXT("GPU 8"),TEXT("GPU 16"),TEXT("Auto"),TEXT("Floor 16")};
                const int32 Num=Rig->Lamps.Num();
                const int32 Policy=FMath::Clamp(Rig->ShadowPolicy,0,3);
                const int32 ModeIndex=FMath::Clamp(Readings.ListMode,0,5);
                Box(Left,Top,Width,122,Panel);
                Box(Left,Top,3,122,Saffron);
                Text(FString::Printf(TEXT("%s    /    %d of %d    /    %s    /    Air %d"),Strategy[Policy],
                    Policy?FMath::Min(Rig->ShadowLimit,Num):Num,Num,Tile[ModeIndex],Rig->LampMedium),Left+16,Top+8,White,1.f);
                const float Bar=(Width-28.f)/FMath::Max(1,Num);
                for(int32 J=0;J<Num;++J)
                {
                    const int32 Bit=1<<J;
                    const bool Low=Readings.ApproximateLights&Bit, Reuse=Readings.ReusedLights&Bit;
                    const bool Draw=Readings.DrawnLights&Bit;
                    FLinearColor Tint=Low?Saffron:Reuse?FLinearColor(.24f,.53f,1.f):Draw?Accent:Dim;
                    const float X=Left+14+Bar*J;
                    Box(X,Top+34,Bar-4,5,Tint);
                    const TCHAR* State=Low?(Reuse?TEXT("Low*"):TEXT("Low")):Reuse?TEXT("Reuse"):
                        (Readings.AnimatedUpdates&Bit)?TEXT("Full"):Draw?TEXT("Static"):TEXT("Off");
                    Text(Num>5?FString::Printf(TEXT("%d"),J+1):FString::Printf(TEXT("%d  %s"),J+1,State),
                        X,Top+42,Tint,Num>10?.76f:.9f);
                }
                if(Num==0) Text(TEXT("No local lights"),Left+16,Top+38,Dim,.94f);
                Text(Preview->ShowStats()?FString::Printf(TEXT("Key %.3f    /    Spot shadows %.3f ms"),
                    Readings.KeyMS,Readings.SpotShadowMS):TEXT("Green   Updated      Blue   Reused      Amber   Static only"),
                    Left+16,Top+68,Dim,.95f);
                Text(Preview->ShowStats()?FString::Printf(TEXT("Lists %.3f    /    Direct %.3f ms"),
                    Readings.ListMS,Readings.DirectMS):TEXT("9   Change strategy      0   Change budget      8   Next view"),
                    Left+16,Top+91,White,.95f);
            }
            else if(Mode>0 && Preview->ShowLegend())
            {
                const TCHAR* Channel[]={TEXT("Composite"),TEXT("Key visibility"),TEXT("Shadow atlas"),
                    TEXT("Open key"),TEXT("Direct only"),TEXT("Unshadowed"),TEXT("Opaque candidates"),
                    TEXT("Inside cones"),TEXT("Fog candidates")};
                Box(26,195,303,42,Panel);
                Text(Channel[FMath::Clamp(Mode,0,8)],47,204,Saffron,1.13f);
            }
        }
        if(Preview->ShowStats())
        {
            const float Left=W/K-357;
            Box(Left,27,331,178,Panel);
            Text(TEXT("FIELD   /   GPU TIMESTAMPS"),Left+18,41,Saffron,1.04f);
            Text(FString::Printf(TEXT("Width %d    /    %d Jacobi     /    %s"),Q.Width,Q.PressureIterations,
                Q.bMacCormack ? TEXT("MacCormack") : TEXT("1st order")),Left+18,69,White,.99f);
            Text(FString::Printf(TEXT("%d samples    /    1:%d    /    %s"),Q.Samples,M->ActiveDownsample,
                Filter[int32(Q.Reconstruction)]),Left+18,95,White,.99f);
            Text(FString::Printf(TEXT("Light %d   /   Shadow %d   /   Self %d"),int32(M->Look.bLighting),
                int32(M->Look.bShadows),int32(M->Look.bSelfShadow)),Left+18,121,Dim,.99f);
            Text(Preview->Path()==3 ? FString::Printf(TEXT("Fog %.2f ms     /     step %d"),M->LastGpuMs,M->SimulationStep) :
                TEXT("Switch to World for GPU results"),Left+18,147,Accent,1.01f);
            Text(Preview->IsManual()?FString::Printf(TEXT("Frame %.1f ms    /    %.0f fps"),Preview->TimeMS(),
                1000/FMath::Max(.01f,Preview->TimeMS())):TEXT("Offline capture    /    fixed clock"),Left+18,173,Dim,.96f);
            const auto* Manager=Preview->GetPortrait();
            if(Manager)
            {
                const auto Timings=Manager->GetPortraitStats();
                Box(Left,211,331,183,Panel);
                Text(FString::Printf(TEXT("PORTRAIT   /   GPU MS      O   %d"),Manager->HistoryMode),Left+18,222,Saffron,1.02f);
                if(Timings.SampleCount>0 && Timings.SkinMS.Num()>=2)
                {
                    for(int32 J=0;J<2;++J)
                        Text(FString::Printf(TEXT("%c    Skin %.3f     /     Draw %.3f"),J?'B':'A',
                            Timings.SkinMS[J],Timings.RasterMS[J]),Left+18,247+J*23,White,.98f);
                    Text(FString::Printf(TEXT("Study %.3f     /     Ink %.3f"),Timings.FilterMS,
                        Timings.CompositeMS),Left+18,293,Accent,.99f);
                    Text(FString::Printf(TEXT("Area %.1f%%     /     %d regions"),100*Timings.ScreenFraction,
                        Timings.Rectangles),Left+18,316,Dim,.99f);
                }
                else Text(TEXT("Awaiting GPU timestamps"),Left+18,254,Dim,.99f);
                const float Fill=Preview->FillTimeMS();
                Text(Fill>=0.f?FString::Printf(TEXT("Pair of fills   %.3f"),Fill):TEXT("Fill    /    UE deferred lights"),
                    Left+18,338,Dim,.94f);
                Text(FString::Printf(TEXT("F7  Scene %d    /    F8  Mutual %d"),
                    int32(Manager->bEnvironment),int32(Manager->bCastAcross)),Left+18,361,Saffron,.97f);
            }
            if(Preview->Path()==3 && M->PassGpuMs.Num()==8)
            {
                const TCHAR* Names[]={TEXT("Advect"),TEXT("Splat"),TEXT("Project"),TEXT("Dye"),
                    TEXT("Lighting"),TEXT("Trace"),TEXT("History"),TEXT("Blend")};
                Box(Left,400,331,142,Panel);
                Text(TEXT("FOG   /   GPU MS"),Left+18,410,Saffron,1.01f);
                for(int32 J=0;J<8;++J)
                    Text(FString::Printf(TEXT("%s  %.3f"),Names[J],M->PassGpuMs[J]),
                        Left+18+147*(J/4),435+23*(J%4),J<4?White:Accent,.95f);
            }
        }
        return;
    }
    if(Id>=6) return;
    const TCHAR* Names[]={TEXT("Colour plume"),TEXT("Radial bursts"),TEXT("Pointer trails"),
        TEXT("Character wake"),TEXT("Cosine palette"),TEXT("Motion study")};
    if(Preview->ShowLegend())
    {
        Box(27,26,303,85,Panel);
        Box(27,26,3,85,Accent);
        Text(FString::Printf(TEXT("UEFluid2DSample    /    0%d"),Id+1),48,37,Accent,1.02f);
        Text(Names[Id],48,60,White,1.67f);
        if(!Preview->IsActive())
        {
            Box(27,114,303,36,Panel);
            Text(TEXT("Fluid disabled    /    Space to resume"),48,121,Accent,1.0f);
        }
        const float Bottom=H/K-94;
        Box(27,Bottom,742,68,Panel);
        Text(TEXT("Drag   Draw ink      Click   Burst      1 - 6   Scenes      V   Variation      Tab   FlowForge"),48,Bottom+10,White,1.06f);
        Text(TEXT("P   Palette      C   Solver      M   Motion      N   Noise      G   Info      H   Hide      Esc   Quit"),48,Bottom+37,Dim,1.02f);
    }
    if(Preview->ShowStats())
    {
        const float Left=W/K-324;
        const int32 Width=FMath::Min(Canvas->SizeX,Preview->Read(TEXT("SimWidth")));
        const float Ms=Preview->TimeMS();
        Box(Left,26,297,138,Panel);
        Text(Preview->Read(TEXT("ComputeSolver"))?TEXT("COMPUTE  /  JACOBI"):TEXT("PIXEL  /  JACOBI"),Left+20,40,Accent,1.14f);
        Text(FString::Printf(TEXT("Grid width %d   /   %d iterations"),Width,Preview->Read(TEXT("PressureIterations"))),Left+20,70,White,1.02f);
        Text(FString::Printf(TEXT("Palette %d     Motion %d     Noise %d"),Preview->Read(TEXT("Palette")),Preview->Read(TEXT("MotionForce")),Preview->Read(TEXT("NoiseForce"))),Left+20,98,Dim,1.02f);
        Text(Preview->IsManual()?FString::Printf(TEXT("Frame   %.2f ms   /   %.0f fps"),Ms,1000.f/FMath::Max(.01f,Ms)):TEXT("Capture   /   fixed time step"),Left+20,126,Dim,1.02f);
    }
    if(Id>=3 && !Preview->SceneReady())
    {
        Box(27,191,757,55,Panel);
        Text(TEXT("Template missing. Run Tools/PrepareTemplate.py or press 1 to return."),48,206,White,1.26f);
    }
}

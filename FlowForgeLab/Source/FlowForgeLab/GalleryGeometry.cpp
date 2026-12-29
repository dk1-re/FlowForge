#include "GalleryGeometry.h"

namespace ForgeSet
{
    static const V X(1,0,0),Y(0,1,0),Z(0,0,1);
    static const C Lapis=Paint(0x0d1824), Fossil=Paint(0x524f45), Blue=Paint(0x243746);
    static const C Bronze=Paint(0x8d4c1b), Gold=Paint(0xd59a4c), Amber=Paint(0xff6c19);

    void FGallery::MakeScreen(FMesh& Rail,FMesh& Panel,int32 Mode)
    {
        // A regular fixture for ray/slab tests. Exactly 14 cm of bronze,
        // 34 cm of clear air, a lintel, and a separate sliding sheet.
        if(Mode==4 || Mode==6)
        {
            for(int32 K=-17;K<=17;++K) Rail.Box(V(K*48.,-300,180),V(14,6,320),Bronze);
            Rail.Box(V(0,-300,210),V(1660,8,18),Gold);
            if(Mode==4) Panel.Box(V(0,-284,192),V(137,5,264),Lapis);
            return;
        }
        if(Mode==5) { Panel.Box(V(0,-216,180),V(2400,12,360),Blue); return; }
        if(Mode==3) { Panel.Box(V(0,-290,208),V(165,9,240),Bronze); return; }
        // The same triangles feed the native sun, the selected local key
        // and cone projections. Support posts sit clear of the column bases.
        for(int32 K=-3; K<3; ++K)
        {
            const V O(400*K+200,-343,0);
            const C Deep=Paint(0x302528);
            for(int32 J:{-1,1})
            {
                V E=O+X*(J*122.);
                Rail.Box(E+Up(163),V(12,12,326),Deep);
                Rail.Box(E+Y*6.+Up(163),V(4,3,326),Gold);
                for(double H:{18.,76.,244.,317.}) Rail.Box(E+Up(H),V(18,20,7),Bronze);
            }
            // The bottom and top chords span the entire opening.
            for(double H : {25.,83.,247.,313.})
            {
                Rail.Box(O+Up(H),V(242,9,9),Deep);
                Rail.Box(O+Up(H+3.8),V(242,12,2.4),Gold);
            }
            for(int32 J=-2;J<=2;++J)
            {
                V Q=O+X*(J*45.);
                auto Diamond=[&](double H,double W,double Z0,double D)
                {
                    const V F=Q+Up(H);
                    for(int Sign:{-1,1})
                    for(int Dir:{-1,1}) Rail.Beam(F+X*(W*Sign),F+Up(Z0*Dir),D,D,Gold);
                };
                Diamond(54,16,27,3.6);
                Rail.Box(Q+Up(122),V(8,7,79),Bronze);
                Diamond(185,18.,34.,4.2);
                Rail.Box(Q+Up(232),V(7,7,38),Bronze);
                Rail.Box(Q+Up(282),V(13,8,65),Bronze);
                Rail.Box(Q+Up(282)+Y*4,V(4,2.8,64),Gold);
                Rail.Tube(Q-Y*4+Up(185),Q+Y*5+Up(185),6.,6.,Bronze,8);
                Rail.Tube(Q+Y*5+Up(185),Q+Y*7+Up(185),5.,3.,Gold,8);
            }
            // A stepped copper sunrise with thick slanted ribs.
            for(int Sign:{-1,1})
            {
                Rail.Beam(O+X*(Sign*117.)+Up(264),O+X*(Sign*81.)+Up(307),6.,8.,Gold);
                Rail.Beam(O+X*(Sign*66.)+Up(311),O+Up(291),7.,5.,Gold);
            }
        }
        if(Mode==2)
        {
            const V Q(0,-268,166);
            Panel.Box(Q,V(122,6,284),Blue);
            for(int S:{-1,1})
            {
                Panel.Box(Q+X*(S*59.),V(5,10,284),Gold);
                Panel.Box(Q+Up(S*139),V(122,10,6),Bronze);
                for(int J:{-1,1}) Panel.Beam(Q+X*(S*42.)+Y*4.,Q+Up(J*87.)+Y*4.,4.,4.,Gold);
            }
            Panel.Arc(Q+Y*4.,X,Z,21.,4.,Gold,48);
        }
    }

    void FGallery::Floor()
    {
        // Cut basalt flags, recessed warm brass, and navigation rings.
        Stone.Box(Up(-24),V(3520,1550,44),Paint(0x060a10));
        for(int I=-16; I<16; ++I)
        for(int J=-7; J<7; ++J)
        {
            V O((I+.5)*100,(J+.5)*100,-4);
            const double K=RNG.FRandRange(.78f,1.08f);
            const bool Edge=J==2 || J==-3;
            const C Base=Edge ? Paint(0x263544) : J>=-2 && J<2 ? Paint(0x454b4f) : Paint(0x1d2f39);
            Stone.Box(O,V(99.2,99.2,8),Tint(Base,K));
        }
        for(int S : {-1,1})
        {
            for(double Offset : {187.,193.,246.,263.,456.})
            {
                Brass.Rect(Y*(Offset*S)+Up(.16),X*1598.,Y*(Offset==193?2.2:.72),Offset<200?Gold:Bronze);
            }
            for(int I=-15; I<=15; ++I)
            {
                V O(I*100,S*220,.3);
                Brass.Rect(O,V(6,6,0),V(-6,6,0),Gold);
                for(int J : {-1,1})
                {
                    Brass.Rect(O+X*(J*27.),X*14.,Y*1.4,Bronze);
                    Brass.Rect(O+X*(J*12.),X*1.,Y*3.3,Gold);
                }
            }
        }
        for(int K=-1; K<=1; K++)
        {
            V O=V(K*800,0,.26);
            for(double R : {39.,112.,119.,152.,157.})
                Brass.Arc(O,X,Y,R,R==119?2.6:1.,R==39 || R==119 ? Gold : Bronze,96);
            for(int I=0; I<64; ++I)
            {
                const double A=Tau*I/64.;
                V U=XY(A),W=Z^U;
                const double H=I%8==0 ? 11 : I%4==0 ? 8 : 3.5;
                Brass.Rect(O+U*(150.-H),U*H,W*(H*.18),Gold);
                if(I%4==0)
                {
                    const double R=I%8==0 ? 107. : 73.;
                    Brass.Tri(O+U*R,O+U*14+W*8,O+U*9,Gold);
                    Brass.Tri(O+U*R,O+U*9,O+U*14-W*8,Bronze);
                }
            }
            Brass.Arc(O,X,Y,1,7,Gold,16);
        }
        // One freestanding parapet for the occlusion and stencil experiments.
        Wall.Box(V(0,-60,54),V(40,210,108),Blue);
        Wall.Box(V(0,-60,12),V(49,220,24),Lapis);
        WallTrim.Box(V(0,-60,105),V(45,215,7),Gold);
        for(int S : {-1,1})
            WallTrim.Box(V(0,-60+S*89,62),V(43,6,80),Bronze);
    }

    void FGallery::Capitals(V O)
    {
        Stone.Box(O+Up(12),V(151,151,24),Lapis);
        Stone.Box(O+Up(27),V(134,134,9),Fossil);
        Brass.Pillar(O+Up(31),6,78,75,Bronze,16);
        Stone.Pillar(O+Up(37),19,74,60,Blue,24);
        Stone.Pillar(O+Up(56),307,60,53,Blue,32);
        Stone.Pillar(O+Up(363),34,53,74,Lapis,24);
        Brass.Pillar(O+Up(396),7,76,78,Gold,16);
        Stone.Box(O+Up(411),V(154,154,16),Fossil);
        for(int I=0; I<16; ++I)
        {
            V N=XY(I*Tau/16),W=Z^N;
            V A=O+N*59.5+Up(63),B=O+N*53.+Up(350);
            Stone.Quad(A-W*5,A+W*5,B+W*5,B-W*5,I%2 ? Lapis : Paint(0x192633));
            if (I%4==0)
            {
                Brass.Quad(A+N-W*2,A+N+W*2,B+N+W*2,B+N-W*2,Gold);
                V D=O+N*59+Up(120);
                Brass.Quad(D+Up(28),D-W*10,D-Up(28),D+W*10,Gold);
                D+=N*.8;
                Glow.Quad(D+Up(18),D-W*4,D-Up(18),D+W*4,Amber);
            }
        }
        for(double Height : {57.,65.,344.,358.,376.})
        {
            double R=Height<100 ? 61.8 : Height>365 ? 65. : 55.;
            Brass.Pillar(O+Up(Height),5,R,R,Height==65?Gold:Bronze,24,false);
        }
        FFlowForgeObstacle Block;
        Block.Shape=EFlowForgeShape::Cylinder;
        Block.Center=FVector2D(O);
        Block.HalfSize=FVector2D(67,67);
        Block.Height=415;
        Blocks.Add(Block);
    }

    void FGallery::Colonnade()
    {
        for(int S : {-1,1})
        {
            const double Side=350*S;
            for(int I=-3; I<=3; ++I)
            {
                V O(I*400,Side,0);
                Capitals(O);
                Stone.Box(O+Up(507),V(128,120,182),Blue);
                if(I==3) continue;
                V Center=O+X*200+Up(397);
                for(int K=0;K<22;++K)
                {
                    double A=Tau*.5*K/22, B=Tau*.5*(K+1)/22;
                    V P=(X*FMath::Cos(A)+Z*FMath::Sin(A))*137.;
                    V Q=(X*FMath::Cos(B)+Z*FMath::Sin(B))*137.;
                    V Top1(P.X,0,203), Top2(Q.X,0,203);
                    Stone.Quad(Center+P-Y*57,Center+Q-Y*57,Center+Q+Y*57,Center+P+Y*57,Blue);
                    const C Shade=Tint(Fossil,K%2 ? .88 : 1.);
                    Stone.Quad(Center+P-Y*57,Center+Top1-Y*57,Center+Top2-Y*57,Center+Q-Y*57,Shade);
                    Stone.Quad(Center+P+Y*57,Center+Q+Y*57,Center+Top2+Y*57,Center+Top1+Y*57,Shade);
                }
                Brass.Arc(Center-Y*(58*S),X,Z,137,7,Gold,32,0,Tau*.5);
                Brass.Arc(Center-Y*(58*S),X,Z,158,2,Gold,32,0,Tau*.5);
                Stone.Box(O+X*200+Up(25)+Y*(196*S),V(398,48,50),Blue);
                Brass.Box(O+X*200+Up(53)+Y*(196*S),V(395,50,5),Bronze);
                // Tall, energy-efficient wall lamps beyond the columns.
                V P=O+X*200+Y*(200*S);
                Stone.Pillar(P+Up(55),32,16,14,Lapis,8);
                Glow.Pillar(P+Up(87),61,5,5,Amber,8);
                Brass.Pillar(P+Up(147),7,11,9,Gold,8);
            }
            Stone.Box(V(0,Side,615),V(3280,192,48),Lapis);
            Brass.Box(V(0,Side-95*S,610),V(3220,8,9),Gold);
            for(int YIndex : {-1,1})
            {
                V Center=V(S*1460,YIndex*383,0);
                Stone.Box(Center+Up(333),V(178,310,666),Blue);
                for(int K=0;K<6;K++)
                {
                    V Base=Center-X*(90*S)+Y*(43.*K-113);
                    Stone.Box(Base+Up(296),V(18,32,592),K%2 ? Lapis : Blue);
                    Brass.Box(Base+Up(302)-X*(11*S),V(4,2,579),Gold);
                }
            }
            SunDial(V(S*1480,0,320),S);
        }
        Stone.Box(V(0,0,652),V(3400,930,42),Paint(0x131f2c));
        for(int I=-3;I<=3;I++)
        {
            V O(I*400,0,347);
            for (int D : {-1,1})
            {
                Stone.Arc(O+X*(D*23),Y*1.,Z,254,29,Blue,48,0,Tau*.5);
                Brass.Arc(O+X*(D*23.6),Y,Z,254,5,Gold,48,0,Tau*.5);
            }
            for(int K=0; K<32; K++)
            {
                double A=Tau*.5*K/32,B=Tau*.5*(K+1)/32;
                V P=O+254*(Y*FMath::Cos(A)+Z*FMath::Sin(A));
                V Q=O+254*(Y*FMath::Cos(B)+Z*FMath::Sin(B));
                Stone.Quad(P-X*23,Q-X*23,Q+X*23,P+X*23,Blue);
            }
            Glow.Arc(O,Y,Z,250,2,Paint(0x782806),48,0,Tau*.5);
        }
    }

    void FGallery::SunDial(V O,double Sign)
    {
        V U=Y*(-Sign), W=Z, F=-X*Sign;
        // An astronomical instrument in front of the sunlit oculus.
        Stone.Box(O-Up(306),V(132,512,28),Blue);
        Brass.Arc(O,U,W,213,16,Bronze,112);
        Brass.Arc(O+F,U,W,206,4,Gold,112);
        Brass.Arc(O+F,U,W,162,4,Gold,96);
        Brass.Arc(O+F,U,W,152,1.5,Bronze,96);
        Glow.Arc(O+F*3,U,W,226,2.4,Amber,112);
        for(int J=0; J<80; J++)
        {
            double A=Tau*J/80;
            V R=U*FMath::Cos(A)+W*FMath::Sin(A);
            V T=-U*FMath::Sin(A)+W*FMath::Cos(A);
            double H=J%10==0 ? 17. : J%5==0 ? 11. : 5.;
            Brass.Rect(O+F*2+R*(204-H),R*H,T*(J%5 ? 1.2:2.4),Gold);
            if(J%10==0)
            {
                V D=O+F*5;
                Brass.Quad(D+R*151,D+R*99+T*12,D+R*57,D+R*99-T*12,Gold);
                Brass.Rect(O+F*2+R*186,R*44,T*1.6,Bronze);
            }
        }
        Stone.Tube(O+F*7,O+F*27,65,66,Lapis,64);
        Glow.Arc(O+F*28,U,W,60,5,Amber,72);
        Glow.Arc(O+F*28,U,W,28,1.4,Amber,56);
        Brass.Arc(O+F*29,U,W,35,5,Gold,56);
        Glow.Quad(O+F*30+W*21,O+F*30-U*9,O+F*30-W*21,O+F*30+U*9,Amber);
        for(int S : {-1,1})
        {
            Stone.Pillar(V(O.X,S*190,0),181,14,11,Blue,16);
            Brass.Pillar(V(O.X,S*190,0)+Up(170),74,5,5,Gold,12);
        }
        for(int J=0;J<5;++J)
            Stone.Box(O-Up(314-J*12)+F*(J*-34+71),V(61,477.-J*18,12),J%2 ? Lapis : Blue);
    }

    void FGallery::Outside()
    {
        Sky.Box(Up(6000),V(22500,22500,17800),Paint(0xffffff));
        // A layered silhouette outside the gallery. Geometry is lit by the same sun as the runners.
        for(int Ring=0;Ring<2;++Ring)
        for(int J=0;J<55;J++)
        {
            double A=(J+.5*Ring)*Tau/55;
            double Span=RNG.FRandRange(65.f,260.f);
            double H=RNG.FRandRange(160.f,870.f);
            V O=XY(A)*(3100.+Ring*1850+RNG.FRandRange(0.f,420.f))-Up(460);
            C Color=Ring ? Paint(0x5d6a70) : Paint(0x334959);
            Stone.Box(O+Up(H*.5),V(Span,Span*.75,H),Color,A);
            Stone.Box(O+Up(H+9),V(Span*1.1,Span*.85,18),Color,A);
            if(J%3==0)
            {
                Stone.Pillar(O+Up(H+17),H*.27,Span*.3,Span*.23,Color,8);
                Brass.Pillar(O+Up(H*1.27+17),Span*.67,Span*.24,0,Bronze,8);
            }
        }
    }

    void FGallery::Build()
    {
        Floor();
        const int32 BeforePosts=Stone.Indices.Num();
        Colonnade();
        // Keep source vertex numbering. Only indices after the floor are eligible.
        Spots.Points=Stone.Points;
        Spots.Indices.Append(Stone.Indices.GetData()+BeforePosts,Stone.Indices.Num()-BeforePosts);
        Outside();
    }
}

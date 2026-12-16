#include "ZSAtelier.h"
namespace ZSAtelier {
void Portrait(Tailor& T,int Id){
 const Look& L=Styles[Id];
 Piece F(T,TEXT("head"),T.At(TEXT("head")));
 const double Jaw=L.Female?5.65:7.25;
 const uint32 Ink=0x211522, Lip=L.Female?0x9c324b:L.Blush;
 // Chin, jaw, cheekbone, temple and forehead. Forward is the mannequin's +Y.
 F.Lathe(L.Skin,{{-3.5,.1,.1,6},{-3,3,3,5.7},{-1,Jaw,6.9,2.6},{2,Jaw+1,8.4,1.5},
 {4.5,8.2,9.35,.95},{7.2,8.75,9.75,.6},{9.7,8.85,9.95,.35},{12,8.95,10.25,.2},
 {15,8.8,9.9,0},{18,7,8,0},{20,.1,.1,0}},40);
 for(double S:{-1.,1.}){
  F.Oval(L.Skin,{S*8.5,0,6},{1.55,1.8,3});
  F.Oval(L.Blush,{S*9.45,.55,6.1},{.7,1.1,1.9});
  if(Id!=3) F.Oval(0xfbc674,{9.35*S,1,3.2},{.62,.68,.95});
  const double Z=L.Female?8.35:8.95;
  // Inset eye whites, iris, rim, pupil and catchlight.
  F.Oval(0xfff2e5,{3.76*S,9.48,Z},{2.28,.91,L.Female?.88:.76},24);
  F.Oval(Ink,{3.58*S,10.42,Z},{1.05,.19,1.05});
  F.Oval(L.Signal,{3.58*S,10.56,Z},{.87,.14,.89});
  F.Oval(0x211527,{3.58*S,10.69,Z+.12},{.52,.08,.72});
  F.Oval(0x1ffffff,{3.58*S-.31,10.77,Z+.45},{.21,.06,.2},10);
  F.Curve(Ink,{1.36*S,10.27,Z-.03},{3.25*S,11.17,Z+1.36},{6.87*S,8.91,Z+1.18},.06,.35,.045);
  F.Curve(L.Blush,{1.6*S,10.2,Z-.25},{4*S,10.76,Z-1.82},{6.3*S,9.02,Z+.28},.03,.16,.07);
  F.Curve(Id==0?0x6a4263:Ink,{1.36*S,10.65,Z+1.39},{4.43*S,10.49,Z+2.96},{7.16*S,7.89,Z+2.67},.27,L.Female?.43:.86,.04);
  if(Id==4)for(int J=0;J<7;J++) F.Oval(0x9e5031,{S*(3.4+J*.51),9.86-J*.27,5.4+FMath::Sin(J*2.)*.58},{.12,.12,.12},8);
 }
 F.Lathe(L.Skin,{{3.7,.16,.28,10.5},{4.22,1.28,1.13,10.56},{4.8,1.08,1.39,10.69},{6.3,.74,.84,10.14},{10.6,.38,.45,10.05}},16);
 for(double S:{-1.,1.}) F.Oval(L.Blush,{.76*S,11.31,4.18},{.36,.21,.13});
 F.Curve(Lip,{-2.61,9.77,2.02},{0,11.49,2.61},{2.61,9.77,2.02},.04,.58,.04);
 F.Curve(L.Blush,{-2.44,9.78,1.95},{0,11.38,1.04},{2.44,9.78,1.95},.04,.66,.04);
 F.Curve(Ink,{-2.6,9.88,2.02},{0,11.96,1.76},{2.6,9.88,2.02},.045,.15,.045);
 if(Id==1 || Id==3){
  const uint32 Beard=Id==1?0x2b1921:0x765043;
  for(double S:{-1.,1.}){
   F.Curve(Beard,{8.65*S,2.5,7},{9.25*S,5,-4},{0,8.55,-2.6},.65,1.72,1.4);
   F.Curve(Beard,{.28*S,10.52,3.18},{2.2*S,10.72,3.2},{3.7*S,9.45,1.4},.35,.82,.08);
  }
  F.Oval(Beard,{0,7.3,-2.3},{4.6,2.7,1.85});
 }
 // Sculpted crown with tapered locks. Different outlines remain legible at distance.
 F.Lathe(L.Hair,{{10.95,9.33,10.71,0},{14.8,9.85,11.26,-.25},{18.3,8.55,9.96,0},{21.2,5.1,6.34,0},{22,.1,.1,0}});
 for(double S:{-1.,1.}) F.Curve(L.Hair,{S*6,-6,16},{S*11,1,12},{S*8.6,4,6},3.1,2.5,.07);
 if(Id==0){
  for(int K=-8;K<=8;K++){
   double X=K*1.08,H=FMath::Abs(X);
   F.Curve(K%4?L.Hair:L.Shine,{X*.53,1,20},{X,12.3,20.4-H*.21},{X,11.55-H*H*.048,11.5+.4*FMath::Sin(K*2.)},1.5,1.8,.48);
   F.Curve(K%3?0xaf80e3:0x8655bc,{X*.85,-2,17},{X*1.6,-19,-7},{X*1.9+6,-21,-49+H},2.1,5.2,.1);
   F.Curve(K%3?L.Hair:0xc79ded,{X*.82,-1,19},{X*1.8,-18,8},{X*2.2+7,-26,-42+H},1.6,3.8,.06);
  }
  for(double S:{-1.,1.}) F.Curve(L.Shine,{S*6,4,19},{S*12,10,6},{S*13,9,-16},2.4,2.7,.06);
 }else if(Id==1){
  for(int J=-3;J<=3;J++)for(int K=-4;K<=4;K++){
   if(J*J+K*K>19)continue;
   V A(K*2.,J*2.5,20-.27*(K*K+J*J));
   F.Curve((J+K)%4?L.Hair:L.Shine,A-V(0,0,2),A+V(2,1,5),A+V(-1,1,4+FMath::Cos(J*3.+K)),1.82,2.34,.5);
  }
 }else if(Id==2){
  F.Oval(L.Signal,{0,-6,21},{4.7,4.5,3.5});
  for(int K=-3;K<=3;K++) F.Curve(K%2?L.Hair:L.Shine,{K*2.1,9,12},{K*3.,5,23},{K*.66,-7,23},1.45,2.75,.6);
  for(int J=0;J<12;J++){
   const double X=-14*FMath::Sin((J+1)*.23),Y=-9-1.4*J,Z=23-4.65*J,S=J%2?1.:-1.;
   F.Curve(J%3?L.Hair:L.Shine,{X-3*S,Y,Z+1},{X+7*S,Y-5,Z-1},{X+2*S,Y-1,Z-7},3.95-J*.15,6-J*.22,2.9-J*.11);
  }
  F.Curve(L.Hair,{-5,-24,-31},{4,-25,-40},{1,-31,-49},3,3,.1);
  F.Curve(L.Shine,{2,9,17},{14,14,10},{8.8,10,2},2.3,1.42,.07);
 }else if(Id==3){
  for(int K=-6;K<=6;K++){
   double X=K*1.33;
   F.Curve(K%3?L.Hair:L.Shine,{X,5,15},{X+8,9,31-FMath::Abs(X*.48)},{X+7,-12,22+K*.6},2.3,3.75,.05);
  }
  F.Curve(L.Shine,{-4,7,18},{8,18,21},{8,10,7},3,2.1,.08);
  F.Curve(L.Hair,{-4,9,16},{-14,11,16},{-11,8,9},2.55,2.76,.1);
 }else{
  for(double S:{-1.,1.}){
   F.Oval(L.Hair,{10*S,-4,19},{6.3,6.4,6.88});
   for(int K=0;K<8;K++){
    F.Curve(K%3?L.Hair:L.Shine,{S*(6+K),-7,15},{S*(19+K),-13,9.-K},{S*(12+K),-9,-10-K*2.1},3,4.6,.13);
    F.Curve(K%3?L.Hair:L.Shine,{9*S,-7,21},{S*(16+FMath::Cos(K*2.)),K-5.,27},{8*S,1,17},1.5,2.5,.3);
   }
   F.Curve(L.Shine,{0,9,15},{12*S,15,22},{10*S,8,4},2.2,2,.08);
  }
 }
 F.Commit();
}
}

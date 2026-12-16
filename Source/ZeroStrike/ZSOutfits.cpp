#include "ZSAtelier.h"
namespace ZSAtelier {
void Outfit(Tailor& T,int Id){
 const Look& L=Styles[Id];
 const uint32 Black=0x181828,Metal=0x6d7583,Glow=L.Signal|0x1000000;
 const double W=L.Female?13.:16., R=L.Female?17.:21.;
 const bool Puff=Id==1||Id==4;
 Piece Core(T,TEXT("spine_02")),Chest(T,TEXT("spine_05")),Hip(T,TEXT("pelvis"));
 Core.Lathe(Id==0||Id==4?L.Skin:Black,{{95,14,10,2},{104,W+1,10,3},{112,W,9,3},{121,W+2,10,3},{130,W+3,10,2}});
 Chest.Lathe(Black,{{117,W+1,10,3},{120,W+2,11,3},{133,R,13,3},{140,R,12,2},{147,R-1,10},{151,8,6},{151,0,0}});
 Chest.Curve(L.Skin,{0,0,145},{0,-3,154},{0,1,167},7,5.4,6);
 Chest.Lathe(L.Cloth,{{146,10,8},{151,10,9},{155,9,8},{155,6,6}});
 Hip.Lathe(L.Cloth,{{84,6,6,1},{89,17,11,1},{96,19,13,2},{104,W+2,11,3},{105,0,0}});
 Hip.Lathe(Black,{{98,19,13,2},{99,19.5,14,2},{104,W+4,13,3},{105,W+1,11,3}});
 Hip.Oval(Metal,{0,16,101},{4,1,3});
 Hip.Line(Glow,{-2,17,101},{2,17,101},.64);
 for(int S:{-1,1}){
  const double D=S;
  const V A(D*R*.69,0,144),B(D*W*.86,4,Id==3?109.:126.);
  Chest.Curve(L.Panel,B,{D*(R-.5),1,136},A,5,9,9,1.35);
  Chest.Curve(L.Panel,{D*8,-6,146},{D*17,-6,164},{D*10,10,144},8,Id==3?10:6,3,.8);
  Chest.Curve(L.Cloth,{D*7,13,Id==3?109.:124.},{D*11,14,139},{D*9,9,151},2,3,2,.55);
  Chest.Line(L.Signal,{D*8,14,133},{D*12,13,138},.6);
  Hip.Oval(Black,{D*16,9,99},{4,3,6});
  Hip.Line(Metal,{D*15,12,100},{D*18,11,100},.55);
  if(Id==3||Id==0||S==1){
   double Len=Id==3?61:Id==0?53:32;
   Hip.Curve(Id==3||Id==0?L.Panel:L.Signal,{D*17,0,103},{D*24,-10,90},{D*29,-27,102-Len},4,Id==3?13:6,1,.21,14);
   Hip.Curve(Glow,{D*18,3,101},{D*26,-6,83},{D*30,-24,104-Len},.65,1,.1);
  }
  auto Bone=[S](const TCHAR* Left,const TCHAR* Right){return FName(S>0?Left:Right);};
  FName U=Bone(TEXT("upperarm_l"),TEXT("upperarm_r")),E=Bone(TEXT("lowerarm_l"),TEXT("lowerarm_r")),H=Bone(TEXT("hand_l"),TEXT("hand_r"));
  V P=T.At(U),Q=T.At(E),J=T.At(H),Dir=(J-Q).GetSafeNormal();
  Piece Sleeve(T,U),Cuff(T,E),Hand(T,H);
  Sleeve.Oval(Id==2?L.Skin:L.Panel,P,{9,9,9});
  Sleeve.Curve(Id==2?L.Skin:L.Panel,P,(P+Q)*.5,Q,8,Puff?14:7,6,1,12,16);
  Sleeve.Curve(Black,P*.35+Q*.65,P*.27+Q*.73,P*.2+Q*.8,Puff?11.6:8,Puff?11.4:8,Puff?10.1:7.6);
  Cuff.Oval(Black,Q,{6,6,6});
  Cuff.Curve(Puff||Id==2?L.Skin:L.Cloth,Q,(Q+J)*.5,J,6,6,3.6);
  Cuff.Line(Black,J-Dir*13,J,5.6);
  Cuff.Line(L.Signal,J-Dir*11,J-Dir*9,6.1);
  Hand.Curve(Black,J,J+Dir*7,J+Dir*15,4,5,2.5);
  Hand.Oval(Black,J+Dir*11,{4.3,4,5});
  Hand.Oval(L.Panel,J+Dir*5+V(D*3,0,0),{2,3,3});
  FName Th=Bone(TEXT("thigh_l"),TEXT("thigh_r")),K=Bone(TEXT("calf_l"),TEXT("calf_r")),F=Bone(TEXT("foot_l"),TEXT("foot_r"));
  V Top=T.At(Th),Knee=T.At(K),Foot=T.At(F);
  Piece Leg(T,Th),Shin(T,K),Boot(T,F,Foot);
  const double Bag=Id==0?8:12;
  Leg.Oval(L.Cloth,Top,{10,11,10});
  Leg.Curve(L.Cloth,Top,(Top+Knee)*.5,Knee,10.5,Bag,7,1.08,14,18);
  V Strap=Top*.58+Knee*.42;
  Leg.Line(Black,Strap,Strap-V(0,0,4),Id==0?10.6:12.3);
  if(Id!=0)Leg.Oval(L.Panel,Strap+V(D*9,2,-4),{4,6,8});
  Leg.Line(L.Signal,Strap+V(D*7,8,-2),Strap+V(D*7,8,-6),.75);
  Shin.Oval(Black,Knee,{7.5,8,8});
  Shin.Oval(L.Cloth,Knee+V(0,6,0),{6,3,7});
  Shin.Curve(L.Cloth,Knee,(Knee+Foot)*.5,Foot,7,Bag*.83,5);
  Shin.Line(Black,Foot,Foot+V(0,0,18),8);
  Shin.Line(L.Panel,Foot+V(0,0,15),Foot+V(0,0,18),8.9);
  Boot.Lathe(Black,{{-8,0,0,6},{-8,7,14,6},{-5,7.4,14.5,6},{0,7,13,5},{5,6,8},{10,6,7},{10,0,0}});
  Boot.Line(L.Signal,{-4,9,3},{4,9,3},.65);
  // Edge binding, shoulder seams and articulated shin guards.
  Chest.Curve(Metal,{D*5,13,123},{D*7,17,136},{D*10,10,149},.34,.6,.32);
  Chest.Curve(L.Panel,{D*5,12,121},{D*10,16,135},{D*17,6,145},.4,2.8,.6);
  Chest.Line(L.Signal,{D*4,14,122},{D*8,14,124},.46);
  Shin.Curve(L.Panel,Knee+V(0,7,-5),Knee+V(0,10,-11),Foot+V(0,8,14),3,4,.3,.38);
  Shin.Line(Metal,Knee+V(-3,9,0),Knee+V(3,9,0),.45);
  for(int I=0;I<3;I++)Boot.Line(Metal,{-4,8.+I*2,5.-I*1.5},{4,8.+I*2,5.-I*1.5},.42);
  Sleeve.Commit();Cuff.Commit();Hand.Commit();Leg.Commit();Shin.Commit();Boot.Commit();
 }
 for(int I=0;I<12;I++){
  auto Mark=[](double X){return V(9+2.6*FMath::Cos(X),15.5,141+2.6*FMath::Sin(X));};
  Chest.Line(0xffffff,Mark(I*.45),Mark((I+1)*.45),.45);
 }
 Chest.Commit();Core.Commit();Hip.Commit();
}
}

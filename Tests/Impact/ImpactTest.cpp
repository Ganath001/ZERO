#include "../../Source/ZeroStrike/ZSImpact.h"
#include <cassert>
int main(){
 FZSImpact S;
 S.Begin();
 S.Hit(2,0,false); S.Hit(2,0,false); S.Hit(1,0,true); S.Hit(1,0,true);
 assert(S.Rows[2].Assists==1&&S.Rows[2].Score==50);
 assert(S.Rows[1].Kills==1&&S.Rows[1].Score==125);
 assert(S.Rows[0].Score==-45);
 S.Finish(false); S.Finish(false);
 assert(S.Rows[0].Score==-50&&S.Rows[1].Score==145);
 S=FZSImpact{}; S.Begin();
 for(int i=0;i<10;++i) S.Use(0);
 S.Objective(0,false); S.Objective(0,false);
 for(int i=6;i<=9;++i)S.Alive[i]=false;
 S.Hit(0,1,true);
 assert(S.Rows[0].Pending==125&&S.Rows[0].Score==55);
 S.Finish(false);
 assert(S.Rows[0].Pending==0&&S.Rows[0].Score==50);
 S.Begin(); S.Hit(0,2,true); S.Objective(0,true); S.Finish(true);
 assert(S.Rows[0].Score==235);
 S=FZSImpact{}; S.Begin();
 for(int i=1;i<=4;++i) S.Hit(0,i,true);
 S.Hit(5,0,true);
 assert(S.Rows[5].Pending==100);
 S.Finish(true);
 assert(S.Rows[5].Score==-5);
 S=FZSImpact{}; S.Begin();
 S.Hit(0,3,false); S.Hit(6,3,true);
 assert(S.Rows[0].Assists==1&&S.Rows[0].Score==50);
 assert(S.Rows[6].Score==125);
 for(int i=6;i<=9;++i) S.Hit(1,i,true);
 S.Hit(0,2,true);
 assert(S.Rows[0].Pending==100);
 S.Finish(false);
 assert(S.Rows[0].Score==45&&S.Rows[6].Score==90);
}

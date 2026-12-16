// Writes every weapon sound in ZSAudioSynth.h to a .wav file so it can be heard outside Unreal.
// Build: g++ -std=c++17 -O2 -I../../Source/ZeroStrike preview.cpp -o preview && ./preview out
#include "ZSAudioSynth.h"
#include <cstdio>
#include <string>
#include <vector>
using namespace ZSSynth;
static void Wav(const std::string& Path,const std::vector<int16_t>& S,int Rate){
 FILE* F=fopen(Path.c_str(),"wb"); if(!F) return;
 auto U32=[&](uint32_t V){fwrite(&V,4,1,F);}; auto U16=[&](uint16_t V){fwrite(&V,2,1,F);};
 uint32_t Bytes=uint32_t(S.size()*2);
 fwrite("RIFF",1,4,F); U32(36+Bytes); fwrite("WAVEfmt ",1,8,F); U32(16); U16(1); U16(1);
 U32(Rate); U32(Rate*2); U16(2); U16(16); fwrite("data",1,4,F); U32(Bytes);
 fwrite(S.data(),2,S.size(),F); fclose(F);
}
int main(int Argc,char** Argv){
 std::string Dir=Argc>1?Argv[1]:".";
 const char* Names[]={"shot_pistol","shot_rifle","shot_sniper","shot_enemy","dry","reload_pistol","reload_rifle","reload_sniper","equip","hit","headshot","kill","jump","land","step","bomb_beep","bomb_planted","bomb_defused","defuse_start","bomb_blast","warp_out","warp_in","echo_throw","echo_form","echo_ready","echo_shatter"};
 const int Rate=48000;
 for(int K=0;K<int(ESfx::Count);K++){
  ESfx S=ESfx(K); int N=int(SfxSeconds(S)*Rate);
  std::vector<int16_t> Buf(N); RenderSfx(S,Buf.data(),N,Rate,1234+K);
  int Peak=0; for(auto V:Buf) Peak=std::max(Peak,abs(int(V)));
  printf("%-14s %5.2fs peak %5d\n",Names[K],SfxSeconds(S),Peak);
  Wav(Dir+"/"+Names[K]+".wav",Buf,Rate);
 }
 // A rifle burst: five shots at the AK-9 fire interval, to hear autofire.
 std::vector<int16_t> Burst(int(1.3f*Rate)), One(int(SfxSeconds(ESfx::ShotRifle)*Rate));
 for(int I=0;I<5;I++){
  RenderSfx(ESfx::ShotRifle,One.data(),int(One.size()),Rate,77+I);
  int Off=int(I*.105f*Rate);
  for(size_t J=0;J<One.size()&&Off+J<Burst.size();J++){ int V=Burst[Off+J]+One[J]/2; Burst[Off+J]=int16_t(std::max(-32767,std::min(32767,V))); }
 }
 Wav(Dir+"/rifle_burst.wav",Burst,Rate);
 // Running: eight footsteps at the run cadence, cycling the four in-game variants.
 std::vector<int16_t> Run(int(3.0f*Rate)), Step(int(SfxSeconds(ESfx::Step)*Rate));
 for(int I=0;I<8;I++){
  RenderSfx(ESfx::Step,Step.data(),int(Step.size()),Rate,0x51EDu+uint32_t(ESfx::Step)*977u+uint32_t(I%4)*7919u);
  int Off=int(I*.34f*Rate);
  for(size_t J=0;J<Step.size()&&Off+J<Run.size();J++){ int V=Run[Off+J]+Step[J]*.6f; Run[Off+J]=int16_t(std::max(-32767,std::min(32767,V))); }
 }
 Wav(Dir+"/run_steps.wav",Run,Rate);
}

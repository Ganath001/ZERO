#pragma once
// Competitive match score and money, CS / Valorant style. Engine-free so Tests/Economy can
// check the rules with plain g++.
//
// - Round 1 is the pistol round: everyone starts with 800.
// - Halftime after round 6: sides switch (you defend from round 7), money goes back to 800,
//   the loss streak clears and round 7 is a second pistol round.
// - Each round opens with a 20 s buy phase behind the spawn barrier.
// - Win a round: +3000. Lose: +1900, then +2400, then +2900 for a third loss in a row and
//   after (the loss bonus). A win resets the loss streak.
// - +200 per kill, +300 for planting the bomb (ZSBomb.h), win or lose. Credits never go above 5000.
// - First to 7 round wins takes the match; the next match starts over with a pistol round.
struct FZSEconomy {
 static constexpr int HalfRounds=6;
 static constexpr int Start=800, Cap=5000, Kill=200, WinIncome=3000, PlantBonus=300;
 static constexpr int LossIncome[3]={1900,2400,2900};
 static constexpr int WinsNeeded=7;
 static constexpr float BuySeconds=20;

 int Wins=0, Losses=0;
 int Credits=Start;
 int Round=0;       // 1 is the pistol round
 int LossStreak=0;  // rounds lost in a row
 int LastIncome=0;  // money from the last round's result, shown on the result screen
 float Buy=0;       // seconds of buy phase left, 0 once the round is live
 bool Won=false;    // last round's result

 void NewMatch(){Wins=Losses=Round=LossStreak=LastIncome=0; Credits=Start; Buy=0; Won=false;}
 void BeginRound(){
  ++Round; Buy=BuySeconds;
  if(Round==HalfRounds+1){Credits=Start; LossStreak=0;}  // halftime
 }
 bool PistolRound() const {return Round==1||Round==HalfRounds+1;}
 bool Halftime() const {return Round==HalfRounds+1;}
 // The player attacks (carries and plants) in the first half and defends in the second.
 bool PlayerAttacks() const {return Round<=HalfRounds;}
 bool Complete() const {return Wins>=WinsNeeded||Losses>=WinsNeeded;}

 void Earn(int Amount){Credits=Credits+Amount>Cap?Cap:Credits+Amount;}
 bool Spend(int Price){
  if(Price>Credits) return false;
  Credits-=Price;
  return true;
 }
 void OnKill(){Earn(Kill);}
 void OnPlant(){Earn(PlantBonus);}
 // What losing this round would pay, given the current streak.
 int LossBonus() const {return LossIncome[LossStreak<2?LossStreak:2];}
 void EndRound(bool bWon){
  Won=bWon;
  if(bWon){++Wins; LastIncome=WinIncome; LossStreak=0;}
  else{++Losses; LastIncome=LossBonus(); ++LossStreak;}
  Earn(LastIncome);
 }
};

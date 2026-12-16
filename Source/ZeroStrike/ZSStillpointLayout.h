#pragma once
// Stillpoint layout data, engine-independent so the navigation tests can compile it without
// Unreal. Every point is a pixel on docs/stillpoint-reference.png (1671 x 941; the map is
// the left 1120 pixels). Pixel "up" becomes +X in the game, pixel "right" becomes +Y.
// See docs/STILLPOINT.md.
namespace ZSStillpointLayout {
struct FPx {float X,Y;};
struct FZSPoly {const FPx* P; int N; bool Closed;};
struct FBlock {float L,T,R,B,H; float Top=0;};  // pixel rectangle, height in metres, and an optional
// crate stacked on the left/top half of it (Top metres high) for a jump-up elevated peek

constexpr float PxToCm=9;             // 1 pixel = 9 cm, so the map is about 94 x 73 m
constexpr FPx MapCentre={560,470};    // this pixel becomes the world origin
constexpr float WallHeight=600;       // cm, floor to ceiling
constexpr float WallThick=100;        // cm
constexpr float PillarSize=150;       // cm, corner pillars

// Outer wall of the whole facility, clockwise from the bottom-left corner of attacker spawn.
inline constexpr FPx Outer[]={{45,730},{45,385},{100,355},{100,310},{150,290},{150,160},{205,95},{205,45},{425,45},{555,125},{650,125},{860,290},{960,290},{960,265},{1085,265},{1085,690},{1010,750},{1000,800},{905,850},{700,850},{700,795},{375,795},{260,705},{205,705},{205,730}};

// Solid rock masses inside the facility, each walled in. These shape the lanes.
inline constexpr FPx RockBLink[]={{165,350},{235,280},{290,315},{360,330},{360,370},{330,440},{200,440},{165,405}};     // between B and mid
inline constexpr FPx RockBTop[]={{505,250},{540,225},{690,225},{780,300},{780,320},{700,365},{560,365},{505,330}};      // right of B
inline constexpr FPx RockEast[]={{665,465},{735,385},{880,385},{960,440},{1010,470},{1010,610},{970,650},{880,590},{760,590},{700,530},{665,505}}; // between mid, A and defenders
inline constexpr FPx RockSouthW[]={{265,560},{300,525},{415,520},{415,690},{305,690},{265,640}};                        // left of the chevron lane
inline constexpr FPx RockSouthE[]={{470,535},{640,535},{665,560},{665,630},{545,630},{510,660},{510,690},{470,690}};    // right of the chevron lane

// Short wall runs that are not closed loops.
inline constexpr FPx RunAtkL[]={{45,575},{85,575}};               // attacker spawn, left of the barrier
inline constexpr FPx RunAtkR[]={{175,575},{195,575},{195,605}};   // attacker spawn, right of the barrier, down to the side door
inline constexpr FPx RunAtkS[]={{195,685},{195,705}};             // attacker spawn, below the side door
inline constexpr FPx RunDefN[]={{960,265},{960,335}};             // defender spawn, above the side door
inline constexpr FPx RunDefS[]={{960,425},{960,450},{985,450}};   // defender spawn, below the side door, to the barrier
inline constexpr FPx RunDefE[]={{1065,450},{1085,450}};           // defender spawn, right of the barrier
inline constexpr FPx RunMid[]={{355,385},{355,500}};              // mid divider
inline constexpr FPx RunBLink[]={{430,315},{430,385}};            // B link divider
inline constexpr FPx RunADoorN[]={{690,680},{690,710}};           // A main door, north post
inline constexpr FPx RunADoorS[]={{690,770},{690,800}};           // A main door, south post

#define ZS_POLY(A,C) FZSPoly{A,int(sizeof(A)/sizeof(A[0])),C}
// Every wall in the map, as polylines.
inline constexpr FZSPoly Walls[]={
 ZS_POLY(Outer,true),
 ZS_POLY(RockBLink,true),ZS_POLY(RockBTop,true),ZS_POLY(RockEast,true),ZS_POLY(RockSouthW,true),ZS_POLY(RockSouthE,true),
 ZS_POLY(RunAtkL,false),ZS_POLY(RunAtkR,false),ZS_POLY(RunAtkS,false),ZS_POLY(RunDefN,false),ZS_POLY(RunDefS,false),
 ZS_POLY(RunDefE,false),ZS_POLY(RunMid,false),ZS_POLY(RunBLink,false),ZS_POLY(RunADoorN,false),ZS_POLY(RunADoorS,false),
};
#undef ZS_POLY

// Cover and solid blocks: left, top, right, bottom pixel, height in metres, then an optional
// stacked crate height. Kept sparse (about two per area); three tiers so height matters:
//  - 2.6 m sight blockers: can't be jumped or seen over, they break long sightlines.
//  - 1.0-1.1 m waist cover: crouch behind it; standing shows your head; jumpable.
//  - stacked (1.1 m base + 1.0 m crate): jump onto the base, then the crate, for a high
//    off-angle peek over the sight blockers, but you are fully exposed up there.
inline constexpr FBlock Blocks[]={
 {405,730,575,795,3.2f},  // the big wall block against the south wall
 // B site: a tall stack that breaks the long sightline, and a jump-up crate stack
 {405,120,440,145,2.6f},{185,235,230,270,1.1f,1.0f},
 // mid: waist-high crouch cover and a tall sight blocker
 {485,480,555,505,1.1f},{555,420,625,445,2.6f},
 // A site: a tall stack and a jump-up crate stack
 {880,655,920,690,2.6f},{720,715,775,740,1.1f,1.0f},
};

// Orange site boundaries painted on the floor, and the site centres (letters).
inline constexpr FPx SiteB[]={{240,105},{285,70},{440,70},{490,120},{490,260},{440,305},{285,305},{240,260}};
inline constexpr FPx SiteA[]={{710,680},{745,625},{900,625},{955,680},{955,800},{900,850},{745,850},{710,800}};
constexpr FPx LetterB={368,195}, LetterA={825,725};

// Spawn barriers (blue light curtains) and spawn rooms.
inline constexpr FPx Barriers[][2]={{{85,575},{175,575}},{{985,450},{1065,450}}};
constexpr FPx SpawnAttack={128,660}, SpawnDefend={1022,355};

// White ceiling lights, red alarm lamps, and breaker panels that cut a local circuit.
inline constexpr FPx Lights[]={{128,650},{1022,350},{130,520},{75,420},{130,320},{200,130},{320,70},{440,250},{360,200},{560,170},{700,210},{810,280},{920,315},{1040,520},{1045,650},{950,760},{780,700},{800,820},{620,520},{520,450},{420,350},{440,600},{230,620},{340,735},{600,745},{685,600},{260,480},{470,390}};
inline constexpr FPx Alarms[]={{300,60},{475,70},{590,155},{800,245},{370,385},{330,520},{580,640},{905,650},{100,385},{1080,500}};
// Breaker panels sit on a wall; Facing is the pixel direction the panel faces (into the room).
struct FBreaker {FPx At; FPx Facing; const char* Name;};
inline constexpr FBreaker Breakers[]={
 {{157,220},{1,0},"B WEST"},        // B, on the west wall
 {{600,372},{0,1},"MID NORTH"},     // mid, on the south face of the rock right of B
 {{1078,600},{-1,0},"A EAST"},      // A approach from defender spawn, east wall
 {{360,697},{0,1},"SOUTH"}  ,        // south corridor, on the rock's south face
};
constexpr float CircuitRadiusPx=260;  // a breaker cuts every light within this many pixels

// Sentinel start spots: two hold defender spawn, two hold A, one holds B.
inline constexpr FPx SentinelSpots[]={{1000,350},{1045,385},{860,725},{760,670},{330,220}};

template<class T,int N> constexpr int Count(const T(&)[N]){return N;}
}

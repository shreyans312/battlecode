@0xa74848c074e193e1;
# Field layouts transcribed from the official unswbc 0.3.6 replay-viewer.vsix
# generated schema (Replay, Event, GameResult). This reads the engine's format.
enum Team { a @0; b @1; }
enum Direction { north @0; east @1; south @2; west @3; }
enum Death { wall @0; self @1; body @2; head @3; invalid @4; }
enum EndReason { eliminated @0; limit @1; }
struct Point { x @0 :Int32; y @1 :Int32; }
struct Standing { count @0 :Int32; longest @1 :Int32; total @2 :Int32; }
struct Result {
  terminated @0 :Bool;
  reason @1 :EndReason;
  union { noWinner @2 :Void; winner @3 :Team; }
  a @4 :Standing;
  b @5 :Standing;
}
struct Action { union { move @0 :List(Direction); split @1 :Int32; suicide @2 :Void; } }
struct Round { round @0 :Int32; }
struct Turn { id @0 :Int32; }
struct Countdown { tile @0 :Point; countdown @1 :Int32; }
struct Tile { tile @0 :Point; pearl @1 :Bool; }
struct DragonAction { id @0 :Int32; action @1 :Action; }
struct Log { id @0 :Int32; text @1 :Text; }
struct Draw { id @0 :Int32; draw @1 :AnyPointer; }
struct Update { id @0 :Int32; facing @1 :Direction; head @2 :Point; tail @3 :Point; }
struct Split {
  parentId @0 :Int32;
  childId @1 :Int32;
  team @2 :Team;
  childFacing @3 :Direction;
  parentBody @4 :List(Point);
  childBody @5 :List(Point);
}
struct DragonDeath { id @0 :Int32; reason @1 :Death; }
struct Event {
  union {
    roundStart @0 :Round;
    turnStart @1 :Turn;
    pearlCountdown @2 :Countdown;
    tileChange @3 :Tile;
    dragonAction @4 :DragonAction;
    engineLog @5 :Log;
    dragonLog @6 :Log;
    dragonIndicator @7 :Log;
    debugDraw @8 :Draw;
    dragonUpdate @9 :Update;
    dragonSplit @10 :Split;
    dragonDeath @11 :DragonDeath;
    sonarPing @12 :AnyPointer;
  }
}
struct Replay {
  map @0 :Text;
  botA @1 :Text;
  botB @2 :Text;
  events @3 :List(Event);
  result @4 :Result;
}

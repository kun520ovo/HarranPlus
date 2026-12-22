// Multiple changing loose targets through production scheduling, identity,
// inventory/capacity and receipt logic, including an exhausted lookup budget.
#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"
#include <vector>
#include <algorithm>
using namespace scheduler_fixture;
namespace {
struct Object {std::uintptr_t root=0,owner=0;int id=0;bool missing=false,taken=false,blocked=false,slow=false;unsigned calls=0,lookups=0,kind=0;float distance=0.0f;};
std::vector<Object> objects;
bool compact=false,reverseOrder=false,refuseOne=false;
unsigned lookupCalls=0;
std::chrono::microseconds slowQueryCost{0};
Object& objectAt(std::uintptr_t root){for(auto& o:objects)if(o.root==root)return o;CHECK(false);return objects[0];}
void setMissing(World& w, Object& o, bool missing) {
  o.missing = missing;
  w.field(o.owner, 0x20, missing ? std::uintptr_t{0} : o.root + 0x28);
}
float* __fastcall positionMany(void* control,float* position){
 const auto root=reinterpret_cast<std::uintptr_t>(control)-0x18;
 auto& o=objectAt(root);position[0]=o.distance;position[1]=position[2]=0.0f;return position;
}
bool __fastcall enumerateMany(void*,NativeVector* out,const float*,float,const void*,bool,const int*){
 std::vector<std::uintptr_t> list;
 for(auto& o:objects)if(!compact||!o.taken)list.push_back(o.root+0x18);
 if(reverseOrder)std::reverse(list.begin(),list.end());
 out->count=out->capacity=static_cast<std::uint32_t>(list.size());out->buffer=0;
 if(!list.empty()){auto* p=std::malloc(list.size()*8);CHECK(p);std::memcpy(p,list.data(),list.size()*8);out->buffer=reinterpret_cast<std::uintptr_t>(p);}return true;
}
void* __fastcall findMany(void*,int id){
 ++lookupCalls;
 for(auto& o:objects)if(o.id==id){
  ++o.lookups;
  return o.missing?nullptr:reinterpret_cast<void*>(o.root+0x28);
 }
 return nullptr;
}
std::uint32_t __fastcall queryMany(void* p,const void*){
 auto& o=objectAt(reinterpret_cast<std::uintptr_t>(p));
 if(o.slow&&slowQueryCost.count()>0)g_budget.started-=slowQueryCost;
 return o.blocked||o.taken?0u:1u;
}
bool __fastcall gateMany(void* p,std::uint32_t a,const void*){auto& o=objectAt(reinterpret_cast<std::uintptr_t>(p));return a==1&&!o.blocked&&!o.taken;}
std::uintptr_t __fastcall addMany(void* actor,void* payload,std::uint32_t origin,bool inherited,std::uint32_t group,void* context){
 CHECK(origin==11||origin==2);return fixtureAdd(actor,payload,2,inherited,group,context);
}
void __fastcall consumeMany(void* actor,void* p,const void* context){
 CHECK(nativeContextGate(context,g_budget.identity));auto& o=objectAt(reinterpret_cast<std::uintptr_t>(p));
 CHECK(!o.missing&&!o.taken&&!o.blocked);++o.calls;++world->fixtureConsumers;
 if(refuseOne&&o.id==100)return;
 hookAddCore(actor,reinterpret_cast<void*>(o.root+kClasses[o.kind].payload),o.kind==0?11u:2u,false,0,nullptr);
 o.taken=true;
}
void setupMany(World& w,unsigned count,unsigned firstMissing,unsigned missingCount,bool mixed=false){
 prepare(w);objects.clear();compact=reverseOrder=refuseOne=false;lookupCalls=0;slowQueryCost=std::chrono::microseconds{0};
 for(unsigned i=0;i<count;++i){
  Object o;o.root=w.allocate(0x600);o.id=100+static_cast<int>(i);o.missing=i>=firstMissing&&i<firstMissing+missingCount;
  o.kind=mixed?i%2:0;const auto& cls=kClasses[o.kind];w.field(o.root,0,w.game.base+cls.primary);w.field(o.root,0x18,w.game.base+cls.control);
  w.field(o.root,0x28,w.game.base+cls.igs);w.field(o.root,0x58,w.game.base+cls.shared);
  const auto owner=w.allocate(0x100);o.owner=owner;w.field(o.root,0x48,owner);w.field(o.root,0x20,owner);
  w.field(owner,0x20,o.missing?std::uintptr_t{0}:o.root+0x28);
  w.field(owner,0x48,w.field<std::uintptr_t>(w.level,8));w.field(owner,0x50,o.id);w.field(owner,0xe8,std::uintptr_t{1});
  if(o.kind==1){w.field(o.root,0x338,1);w.field(o.root,0x4f0,std::uint32_t{0xffffffffu});}
  w.sitem(o.root+cls.payload,w.descriptors[0],10);objects.push_back(o);
 }
 w.engine.jump(0x299560,reinterpret_cast<std::uintptr_t>(&enumerateMany));w.engine.jump(0x29a450,reinterpret_cast<std::uintptr_t>(&findMany));
 w.engine.jump(0x13c920,reinterpret_cast<std::uintptr_t>(&positionMany));
 w.game.jump(kClasses[0].query,reinterpret_cast<std::uintptr_t>(&queryMany));w.game.jump(kClasses[0].gate,reinterpret_cast<std::uintptr_t>(&gateMany));
 w.game.jump(kClasses[1].query,reinterpret_cast<std::uintptr_t>(&queryMany));w.game.jump(kClasses[1].gate,reinterpret_cast<std::uintptr_t>(&gateMany));
 auto owner=w.field<std::uintptr_t>(w.player,0xe58),table=w.field<std::uintptr_t>(owner,0xd0),rows=w.field<std::uintptr_t>(table,0);
 w.field(w.field<std::uintptr_t>(rows,0x32a*8),8,0.0f);
 g_consumerOverride.store(&consumeMany);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addMany));
}
void rounds(unsigned n) {
  const auto scans = g_scans.load();
  for (unsigned i = 0; i < n; ++i) tick(0.125f);
  CHECK(g_scans.load() == scans + n);
}
void allExpected(unsigned expected){unsigned taken=0;for(auto& o:objects){CHECK(o.calls<=1);if(o.taken)++taken;}CHECK(taken==expected);}
}
int main(){
 SetUnhandledExceptionFilter(fixture::exceptionReport);
 run("a full history worth of denied objects cannot block a fresh pickup", [] {
   std::vector<std::array<unsigned char, 0x700>> samples(kMaximumObjects);
   World current;
   prepare(current);
   selectClass(current, 0);
   enumerateBody = true;
   action = 0;
   const auto templateRoot = current.target;
   const auto templateOwner = current.field<std::uintptr_t>(templateRoot, 0x48);
   const auto before = g_actionSkips.load();
   int localId = 100;
   for (auto& sample : samples) {
     std::memcpy(sample.data(), reinterpret_cast<const void*>(templateRoot), 0x600);
     std::memcpy(sample.data() + 0x600, reinterpret_cast<const void*>(templateOwner), 0x100);
     const auto root = reinterpret_cast<std::uintptr_t>(sample.data());
     const auto owner = root + 0x600;
     const auto back = root + 0x28;
     std::memcpy(sample.data() + 0x48, &owner, sizeof(owner));
     std::memcpy(sample.data() + 0x20, &owner, sizeof(owner));
     std::memcpy(sample.data() + 0x620, &back, sizeof(back));
     std::memcpy(sample.data() + 0x650, &localId, sizeof(localId));
     ++localId;
     current.target = root;
     const auto skipped = g_actionSkips.load();
     for (unsigned attempt = 0; attempt < 4 && g_actionSkips.load() == skipped; ++attempt) tick();
   }
   CHECK(g_actionSkips.load() == before + kMaximumObjects && g_historyCount == 0);
   CHECK(current.fixtureConsumers == 0);
   current.target = templateRoot;
   action = 1;
   rounds(4);
   CHECK(g_historyCount == 1 && current.fixtureConsumers == 1 && current.field<int>(current.money, 0x40) == 600);
 });
 run("few successes then four unresolvable objects must not starve the rest",[]{
  World w;setupMany(w,18,2,4);const auto before=g_success.load();rounds(24);
  std::fprintf(stderr,"MANY_TARGET_DIAG taken=%u expected=14 scans=24 cursor=%u\n",w.fixtureConsumers,g_budget.roundRobin);
  allExpected(14);CHECK(g_success.load()==before+14&&w.field<int>(w.money,0x40)==640);
 });
 for(bool shrink:{false,true})run("more than24 candidates drain across scans without duplicate awards",[shrink]{
  World w;setupMany(w,63,5,9);compact=shrink;const auto before=g_success.load();rounds(64);allExpected(54);
  CHECK(g_success.load()==before+54&&w.field<int>(w.money,0x40)==1040);rounds(12);allExpected(54);
 });
 run("later valid targets get a turn with reordered mixed unresolvable objects",[]{
  World w;setupMany(w,19,0,6);reverseOrder=true;rounds(32);allExpected(13);
 });
 run("native rejection can recover without blocking different targets",[]{
  World w;setupMany(w,15,2,4);objects[8].blocked=true;rounds(24);allExpected(10);
  objects[8].blocked=false;rounds(24);allExpected(11);
 });
 run("temporarily invalid identity eventually becomes available",[]{
  World w;setupMany(w,18,2,4);rounds(24);allExpected(14);
  for(auto& o:objects)setMissing(w,o,false);rounds(24);allExpected(18);
  CHECK(lookupCalls==0u);
 });
 run("one refused target backs off without blocking every later target from draining",[]{
  World w;setupMany(w,18,2,4);refuseOne=true;const auto good=g_success.load(),skips=g_capacitySkips.load();
  rounds(24);
  unsigned taken=0;
  for(std::size_t i=0;i<objects.size();++i){if(i>0)CHECK(objects[i].calls<=1);if(objects[i].taken)++taken;}
  CHECK(taken==13&&!objects[0].taken&&objects[0].calls>=1&&g_success.load()==good+13&&g_capacitySkips.load()>skips);
  // Once surrounding pickups finish and inventory stabilizes, the refused target makes zero further Consumer calls.
  const auto callsBefore=objects[0].calls;
  rounds(24);
  CHECK(objects[0].calls==callsBefore&&w.field<int>(w.money,0x40)==630);
 });
 run("mixed loose drops and corpse loot continue after failed identities",[]{
  World w;setupMany(w,22,3,7,true);compact=true;const auto before=g_success.load();rounds(36);allExpected(15);
  CHECK(g_success.load()==before+15&&w.field<int>(w.money,0x40)==650);
 });
 run("28 mixed targets with no crosshair drain cleanly with zero slow 0x29a450 lookups",[]{
  World w;setupMany(w,32,0,0,true);
  w.field(w.player,0x14a0,std::uintptr_t{0});
  for(unsigned i=0;i<objects.size();++i){
   if(i==0)objects[i].blocked=true;
   else if(i==1)objects[i].distance=10.01f;
   else if(i==2)objects[i].distance=10.0f;
   else if(i==3)objects[i].distance=9.9f;
   else if(i==4)setMissing(w,objects[i],true);
   else if(i==5)objects[i].distance=10.01f;
   else objects[i].distance=1.5f+0.1f*static_cast<float>(i%20);
  }
  // 32 total - 1 blocked - 2 out-of-range (10.01m) - 1 invalid identity = 28 eligible targets.
  const auto before=g_success.load();
  rounds(16);
  allExpected(28);
  CHECK(g_success.load()==before+28&&w.field<int>(w.money,0x40)==500+280);
  CHECK(lookupCalls==0u);
  for(unsigned i=0;i<objects.size();++i){
   const bool eligible=!objects[i].blocked&&!objects[i].missing&&objects[i].distance<=10.0f;
   CHECK(objects[i].taken==eligible&&objects[i].calls==unsigned(eligible));
   CHECK(objects[i].lookups==0u);
  }
 });
 run("one slow query target at the head cannot starve fast neighbors",[]{
  World w;setupMany(w,16,0,0,true);
  w.field(w.player,0x14a0,std::uintptr_t{0});
  slowQueryCost=std::chrono::microseconds(2000);
  objects[0].slow=true;objects[0].distance=4.9f;
  objects[1].slow=true;objects[1].blocked=true;objects[1].distance=2.0f;
  const auto before=g_success.load();
  rounds(8);
  allExpected(15);
  CHECK(g_success.load()==before+15&&w.field<int>(w.money,0x40)==650);
  CHECK(lookupCalls==0u);
  CHECK(objects[0].taken&&objects[0].lookups==0u);
  CHECK(!objects[1].taken&&objects[1].calls==0);
 });
 std::printf("PASS many targets: %u cases %u assertions; production scan/identity/capacity/receipt, private fixtures only\n",cases,assertions.load());
}

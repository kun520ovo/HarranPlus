#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"
#include "../../src/runtime/version_guard.hpp"
using namespace scheduler_fixture;
namespace {
HMODULE nativeImage=nullptr;
std::uintptr_t parentBox=0,childTwo=0,listOne=0,listTwo=0,spawnerObj=0,collectableObj=0;
bool closedStart=false,capacityAllows=true,partialAdd=false,refuseConsumer=false;
unsigned visuals=0,disabledItems=0,opens=0,copyCalls=0;
std::array<std::uintptr_t,3> selectedObjects{};
std::uint32_t selectedCount=0;
void nativeCode(World& w,std::size_t rva,std::size_t size){executable(w.game,rva,reinterpret_cast<unsigned char*>(nativeImage)+rva,size);}
bool __fastcall yes(void*){return true;}
bool __fastcall no(void*){return false;}
void* __fastcall nullObject(void*){return nullptr;}
void __fastcall nothing(void*){}
float __fastcall clockValue(void*){return 123.0f;}
void* __fastcall castActor(void* object,int,void*,void*,int){return object;}
int __fastcall countStub(void*){return 0;}
bool __fastcall canAdd(void*,void*,bool,bool){return capacityAllows;}
void __fastcall copyItem(void* dest,void* source){
  const auto src=reinterpret_cast<std::uintptr_t>(source);
  CHECK(src==world->target+0x330||src==childTwo+0x330||(spawnerObj&&src==spawnerObj+0x380));
  std::memcpy(dest,source,0xc0);++copyCalls;
}
bool __fastcall emptyItem(void* value){return *static_cast<int*>(value)==0;}
void __fastcall disableItem(void* control,bool active){
  CHECK(!active);const auto object=reinterpret_cast<std::uintptr_t>(control)-0x18;
  CHECK(object==world->target||object==childTwo);++disabledItems;
  world->field(object,0x1b0,std::uint8_t{0});
}
void __fastcall spawnerHide(void* spawner){
  const auto object=reinterpret_cast<std::uintptr_t>(spawner);
  CHECK(object==spawnerObj);++disabledItems;
  world->field(object,0x1b0,std::uint8_t{0});
}
void __fastcall updateVisual(void* box,int,void*,bool,bool){
  CHECK(reinterpret_cast<std::uintptr_t>(box)==parentBox);
  CHECK(world->field<std::int32_t>(parentBox,0x338)==1);++visuals;
}
void* __fastcall visualObject(void*){return reinterpret_cast<void*>(1);}
int __fastcall visualState(void*){return 1;}
void __fastcall childrenReady(void* box){
  CHECK(reinterpret_cast<std::uintptr_t>(box)==parentBox);++opens;
  for(auto object:{world->target,childTwo}){world->field(object,0x400,std::uint8_t{0});world->field(object,0x1a8,std::uint8_t{1});world->field(object,0x1b0,std::uint8_t{1});}
}
bool __fastcall enumerateBoxes(void*,NativeVector* out,const float*,float,const void*,bool,const int*){
  auto* values=static_cast<std::uintptr_t*>(std::malloc(selectedCount*8));CHECK(values);
  for(unsigned n=0;n<selectedCount;++n)values[n]=selectedObjects[n]+0x18;
  out->buffer=reinterpret_cast<std::uintptr_t>(values);out->count=out->capacity=selectedCount;return true;
}
void* __fastcall resolveBoxes(void*,std::int32_t id){
  return reinterpret_cast<void*>((id==42?world->target:id==43?parentBox:id==44?childTwo:id==45?spawnerObj:id==46?collectableObj:0)+0x28);
}
std::array<unsigned, 3> boxLookups{};
void* __fastcall slowBoxLookup(void* level, std::int32_t id) {
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level && id >= 42 && id <= 44);
  ++boxLookups[id - 42];
  g_budget.started -= kPickupWorkTime;
  return resolveBoxes(level, id);
}
unsigned slowTargetLookups = 0;
std::chrono::microseconds slowTargetCost{0};
void* __fastcall slowTargetLookup(void* level, std::int32_t id) {
  CHECK(reinterpret_cast<std::uintptr_t>(level) == world->level);
  ++slowTargetLookups;
  g_budget.started -= slowTargetCost;
  return resolveBoxes(level, id);
}
float* __fastcall boxPosition(void*, float* position) {
  position[0] = targetDistance;
  position[1] = position[2] = 0.0f;
  return position;
}
std::uintptr_t __fastcall addBoxItem(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player&&origin==2&&!flag&&group==0&&!context);
  const auto payloadAddr=reinterpret_cast<std::uintptr_t>(payload);
  CHECK(payloadAddr!=world->target+0x330&&payloadAddr!=childTwo+0x330&&(!spawnerObj||payloadAddr!=spawnerObj+0x380));
  PayloadView view;CHECK(borrowedPayload(payloadAddr,view));++world->fixtureAdds;
  if(partialAdd)return 0;
  auto item=world->allocate(0x140);world->sitem(item+0x40,view.descriptor.address,view.count);
  auto count=world->field<std::uint32_t>(world->net,0x48);auto data=world->field<std::uintptr_t>(world->net,0x40);
  auto next=world->allocate((count+1)*8);
  for(unsigned n=0;n<count;++n)world->field(next,n*8,world->field<std::uintptr_t>(data,n*8));
  world->field(next,count*8,item);world->field(world->net,0x40,next);world->field(world->net,0x48,count+1);world->field(world->net,0x4c,count+1);
  return item;
}
void __fastcall consumeBox(void*,void* object,const void* context){
  CHECK(nativeContextGate(context,g_budget.identity));++world->fixtureConsumers;
  if(refuseConsumer)return;
  const auto address=reinterpret_cast<std::uintptr_t>(object);
  const auto clsIdx=matchPrimaryClassIndex(world->game.base,address);
  CHECK(clsIdx<std::size(kClasses));
  const auto& cls=kClasses[clsIdx];
  auto action=gameFunction<QueryAction>(cls.query)(object,context);
  if(!gameFunction<GateAction>(cls.gate)(object,action,context))return;
  gameFunction<SubmitAction>(cls.submit)(object,action,context);
}
void __fastcall consumeWithoutRemoval(void* actor, void* object, const void* context) {
  consumeBox(actor, object, context);
  const auto address = reinterpret_cast<std::uintptr_t>(object);
  const bool placed = address == spawnerObj;
  CHECK(disabledItems == 1 && world->field<std::uint8_t>(address, placed ? 0x47d : 0x400) == 1);
  world->field(address, placed ? 0x47d : 0x400, std::uint8_t{0});
  world->field(address, 0x1b0, std::uint8_t{1});
}
std::uintptr_t ammoWallet = 0;
std::uint32_t ammoBulletId = 0;
std::int32_t ammoCapacity = 0;
std::uintptr_t __fastcall addAmmoBox(void* actor, void* payload, std::uint32_t origin, bool flag, std::uint32_t group, void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && origin == 2 && !flag && group == 0 && !context);
  PayloadView view; CHECK(borrowedPayload(reinterpret_cast<std::uintptr_t>(payload), view) && view.descriptor.type == 4);
  const auto data = world->field<std::uintptr_t>(ammoWallet, 0x40);
  const auto key = world->field<std::uint32_t>(data, 0);
  CHECK(key == ammoBulletId);
  const auto old = world->field<std::int32_t>(data, 4);
  const auto updated = old + view.count > ammoCapacity ? ammoCapacity : old + view.count;
  world->field(data, 4, updated);
  ++world->fixtureAdds;
  return 0; // Real InventoryAmmo::Add returns nullptr; ItemSpawner::Submit confirms via 0x7114a0.
}
bool __fastcall hasCollectableStub(void* actor, const std::uint32_t* id) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && id != nullptr);
  const auto data = world->field<std::uintptr_t>(world->state, 0x40);
  const auto count = world->field<std::uint32_t>(world->state, 0x48);
  for (std::uint32_t i = 0; i < count; ++i)
    if (world->field<std::uint32_t>(data, static_cast<std::uintptr_t>(i) * 8) == *id) return true;
  return false;
}
bool __fastcall addCollectableStub(void* actor, const std::uint32_t* id, std::uint8_t flag4, std::uint8_t flag5) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && id != nullptr && flag4 == 0 && flag5 == 1);
  if (hasCollectableStub(actor, id)) return false;
  const auto count = world->field<std::uint32_t>(world->state, 0x48);
  const auto oldData = world->field<std::uintptr_t>(world->state, 0x40);
  const auto nextData = world->allocate(static_cast<std::size_t>(count + 1) * 8);
  for (std::uint32_t i = 0; i < count; ++i)
    world->field(nextData, static_cast<std::uintptr_t>(i) * 8, world->field<std::uint64_t>(oldData, static_cast<std::uintptr_t>(i) * 8));
  StateRow row{}; row.id = *id; row.flag4 = flag4; row.flag5 = flag5;
  world->field(nextData, static_cast<std::uintptr_t>(count) * 8, row);
  world->field(world->state, 0x40, nextData);
  world->field(world->state, 0x48, count + 1);
  world->field(world->state, 0x4c, count + 1);
  ++world->fixtureAdds;
  return true;
}
void __fastcall initStackSItemStub(void* out) {
  std::memset(out, 0, 0xa0);
  const auto proxy = reinterpret_cast<std::uintptr_t>(out) + 0x18;
  *reinterpret_cast<std::uintptr_t*>(proxy) = world->game.base + 0x1563750;
}
void* __fastcall itemRegistryStub() { return reinterpret_cast<void*>(world->game.base + 0x1d0b2f0); }
bool __fastcall fillItemFromIdStub(void*, const std::uint32_t*, void*) { return false; }
void __fastcall collectableHideStub(void* obj) {
  const auto address = reinterpret_cast<std::uintptr_t>(obj);
  CHECK(address == collectableObj);
  ++disabledItems;
  world->field(address, 0x1a8, std::uint8_t{0});
}
std::uintptr_t __fastcall useSnack(void* actor, void* payload, std::uint32_t origin, bool inherited,
                                   std::uint32_t group, void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && origin == 2 && !inherited && !group && !context);
  PayloadView input;
  CHECK(borrowedPayload(reinterpret_cast<std::uintptr_t>(payload), input));
  CHECK(input.descriptor.type == 2 && input.descriptor.category == 7 && input.descriptor.id >= 260 && input.descriptor.id <= 268);
  ++world->fixtureAdds;
  return partialAdd ? 0 : reinterpret_cast<std::uintptr_t>(payload);
}
std::uintptr_t __fastcall mergeMedkit(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player && origin==2 && !flag && !group && !context);
  PayloadView view;CHECK(borrowedPayload(reinterpret_cast<std::uintptr_t>(payload),view) && view.descriptor.id==463);
  const auto data=world->field<std::uintptr_t>(world->net,0x40), item=world->field<std::uintptr_t>(data,0);
  const auto old=world->field<int>(item,0x40);
  CHECK(old+view.count<=view.descriptor.maximum);world->field(item,0x40,old+view.count);
  ++world->fixtureAdds;return item;
}
void identity(World& w,std::uintptr_t object,std::size_t type,int id){
  const auto& cls=kClasses[type];w.field(object,0,w.game.base+cls.primary);w.field(object,0x18,w.game.base+cls.control);
  w.field(object,0x28,w.game.base+cls.igs);w.field(object,0x58,w.game.base+cls.shared);w.field(object,0x50,std::uint8_t{1});
  auto owner=w.allocate(0x100);w.field(object,0x48,owner);w.field(object,0x20,owner);w.field(owner,0x20,object+0x28);
  w.field(owner,0x48,w.field<std::uintptr_t>(w.level,8));w.field(owner,0x50,id);w.field(owner,0xe8,std::uintptr_t{1});
}
std::uint32_t __fastcall simpleBoxQuery(void* object,const void*){
  const auto state=world->field<std::int32_t>(reinterpret_cast<std::uintptr_t>(object),0x338);
  return state==2?6u:state==1?1u:60u;
}
bool __fastcall simpleBoxGate(void* object,std::uint32_t action,const void* context){return simpleBoxQuery(object,context)==action;}
void __fastcall simpleBoxConsumer(void* actor,void* object,const void* context){
  CHECK(nativeContextGate(context,g_budget.identity));++world->fixtureConsumers;
  if(simpleBoxQuery(object,context)==6){world->field(reinterpret_cast<std::uintptr_t>(object),0x338,1);return;}
  hookAddCore(actor,reinterpret_cast<void*>(world->mainPayload),2,false,0,nullptr);
}
bool __fastcall emptyRadius(void*, NativeVector*, const float*, float, const void*, bool, const int*) {
  return false;
}
void __fastcall delayedSimpleConsumer(void* actor, void* object, const void* context) {
  if (simpleBoxQuery(object, context) == 6) { ++world->fixtureConsumers; return; }
  simpleBoxConsumer(actor, object, context);
}
struct NativeBox {
 World& w;
 explicit NativeBox(World& value,bool closed=false):w(value){
  prepare(w);closedStart=closed;capacityAllows=true;partialAdd=refuseConsumer=false;visuals=disabledItems=opens=copyCalls=0;spawnerObj=0;collectableObj=0;
  parentBox=w.allocate(0x500);childTwo=w.allocate(0x410);listOne=w.allocate(0x30)+0x20;listTwo=w.allocate(0x30)+0x20;
  identity(w,w.target,kContainerItemIndex,42);identity(w,parentBox,kComplexContainerIndex,43);identity(w,childTwo,kContainerItemIndex,44);
  const auto plastic=w.descriptor(5,0x1557e68,5,18,1999998,"Craft_PlasticTube");
  std::uintptr_t pool=0,data=0;CHECK(readField(w.game.base+0x1d0b2f0,0x68,pool)&&readField(pool-0x18,0,data));
  w.field(pool-0x10,0,std::uint32_t{6});w.field(data,5*8,plastic);
  for(auto object:{w.target,childTwo}){
    std::array<unsigned char,0xc0> blank{};w.game.copy(object+0x330-w.game.base,blank.data(),blank.size());
    w.sitem(object+0x330,plastic,1);w.field(object,0x3f8,parentBox);w.field(object,0x400,static_cast<std::uint8_t>(closed?1:0));
    w.field(object,0x1a0,w.game.base+0x165cb60);w.field(object,0x1a8,std::uint8_t{1});w.field(object,0x1b0,static_cast<std::uint8_t>(!closed));
  }
  w.mainPayload=w.target+0x330;w.field(parentBox,0x338,closed?2:1);
  w.field(parentBox,0x4a0,listOne);w.field(parentBox,0x4a8,listTwo);w.field(parentBox,0x4b0,std::uint32_t{2});
  w.field(listOne,0,listTwo);w.field(listOne,8,std::uintptr_t{0});w.field(listOne-0x20,0,w.target+0x58);w.field(listOne-0x18,0,w.target);
  w.field(listTwo,0,std::uintptr_t{0});w.field(listTwo,8,listOne);w.field(listTwo-0x20,0,childTwo+0x58);w.field(listTwo-0x18,0,childTwo);
  w.field(w.player,0x50,std::uint8_t{1});auto bd8=w.allocate(0x40);w.field(w.player,0xbd8,bd8);
  w.field(w.player,0x330,w.game.base+0x1800000);w.game.put(0x1800000+8,reinterpret_cast<std::uintptr_t>(&nullObject));
  w.field(w.player,0x900,w.game.base+0x1800100);w.game.put(0x1800100+0x58,reinterpret_cast<std::uintptr_t>(&yes));
  w.game.put(0x1702250+0x690,reinterpret_cast<std::uintptr_t>(&yes));w.game.put(GameLayout::playerVtableRva+0x878,reinterpret_cast<std::uintptr_t>(&no));
  w.game.put(0x1701b70+0xa0,reinterpret_cast<std::uintptr_t>(&canAdd));w.game.put(0x1701b70+0x60,w.game.base+0xbd0e20);
  w.game.put(0x165ba58+0x610,w.game.base+0xa69e10);w.game.put(0x165cb60+0x50,w.game.base+0x84900);w.game.put(0x165cb60+0x40,w.game.base+0x849a0);
  w.game.put(0x1546cb0+0x610,w.game.base+0x70cc30);w.game.put(0x15485a8+0x610,w.game.base+0x70cc30);
  w.game.put(0x1546ae0+0x50,w.game.base+0x84900);w.game.put(0x1546ae0+0x40,w.game.base+0x849a0);
  w.game.put(0x165c078+0x1a8,reinterpret_cast<std::uintptr_t>(&disableItem));
  for(auto boxVt:{std::uintptr_t{0x165a950},std::uintptr_t{0x165cfd8}}){
    w.game.put(boxVt+0x618,w.game.base+0xa57bf0);w.game.put(boxVt+0x610,w.game.base+0xa6dbf0);
    w.game.put(boxVt+0x568,reinterpret_cast<std::uintptr_t>(&visualObject));w.game.put(boxVt+0x588,reinterpret_cast<std::uintptr_t>(&visualState));
    w.game.put(boxVt+0x640,reinterpret_cast<std::uintptr_t>(&childrenReady));
  }
  w.game.put(0x137ec48,reinterpret_cast<std::uintptr_t>(&yes));w.game.put(0x137ac28,reinterpret_cast<std::uintptr_t>(&nothing));
  w.game.put(0x137e980,reinterpret_cast<std::uintptr_t>(&clockValue));w.game.put(0x137aec0,reinterpret_cast<std::uintptr_t>(&nothing));
  w.game.put(0x137a3d0,reinterpret_cast<std::uintptr_t>(&std::free));
  for(auto spec:{std::pair<std::size_t,std::size_t>{0xa69fd0,0x11a},{0xa6a230,0x48},{0xa6a280,0x21e},
   {0xa69e10,11},{0xa6a5c0,0x5d},{0xbd0e20,0x1b8},{0x84900,0x29},{0x849a0,5},{0xa6d0f0,0x111},
   {0xa6d610,0xde},{0xa6d6f0,0x25f},{0xa6dbf0,0xba},{0xef7140,0x6d},{0xa57bf0,7},
   {0x70ec00,0x11a},{0x70eee0,0x92},{0x70ef80,0x1a1},{0x70cc30,8},
   {0xa687b0,0xf2},{0xa688b0,0x78},{0xa68930,0x1e0}})nativeCode(w,spec.first,spec.second);
  w.game.put(0x1563750+0xb58,reinterpret_cast<std::uintptr_t>(&nullObject));
  w.game.jump(0xef0fd0,reinterpret_cast<std::uintptr_t>(&yes));
  w.game.jump(0xbb9690,reinterpret_cast<std::uintptr_t>(&hasCollectableStub));
  w.game.jump(0xbb9720,reinterpret_cast<std::uintptr_t>(&addCollectableStub));
  w.game.jump(0x6f27e0,reinterpret_cast<std::uintptr_t>(&initStackSItemStub));
  w.game.jump(0x6f4a20,reinterpret_cast<std::uintptr_t>(&itemRegistryStub));
  w.game.jump(0x6f9db0,reinterpret_cast<std::uintptr_t>(&fillItemFromIdStub));
  w.game.jump(0xa69ba0,reinterpret_cast<std::uintptr_t>(&collectableHideStub));
  w.game.jump(0x721d90,reinterpret_cast<std::uintptr_t>(&yes));
  w.game.jump(0x6f2880,reinterpret_cast<std::uintptr_t>(&copyItem));w.game.jump(0x7114a0,reinterpret_cast<std::uintptr_t>(&emptyItem));
  w.game.jump(0x3bda30,reinterpret_cast<std::uintptr_t>(&nothing));w.game.jump(0x3ba030,reinterpret_cast<std::uintptr_t>(&nothing));w.game.jump(0x3baeb0,reinterpret_cast<std::uintptr_t>(&nothing));
  w.game.jump(0x134ec60,reinterpret_cast<std::uintptr_t>(&castActor));w.game.jump(0xbda520,reinterpret_cast<std::uintptr_t>(&countStub));
  w.game.jump(0xbcd0c0,reinterpret_cast<std::uintptr_t>(&nullObject));w.game.jump(0x70ebb0,reinterpret_cast<std::uintptr_t>(&spawnerHide));w.game.jump(0x70f5b0,reinterpret_cast<std::uintptr_t>(&nothing));
  w.game.jump(0xef71b0,reinterpret_cast<std::uintptr_t>(&yes));w.game.jump(0xc7cbe0,reinterpret_cast<std::uintptr_t>(&nothing));w.game.jump(0xef4340,reinterpret_cast<std::uintptr_t>(&updateVisual));
  w.game.jump(kAddCoreRva,reinterpret_cast<std::uintptr_t>(&hookAddCore));
  w.engine.jump(0x299560,reinterpret_cast<std::uintptr_t>(&enumerateBoxes));w.engine.jump(0x29a450,reinterpret_cast<std::uintptr_t>(&resolveBoxes));
  w.engine.jump(0x13c920,reinterpret_cast<std::uintptr_t>(&fixturePosition));
  g_consumerOverride.store(&consumeBox);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addBoxItem));
  selectedObjects={parentBox,w.target,childTwo};selectedCount=3;
 }
 ~NativeBox()=default;
};
}
int wmain(int argc,wchar_t** argv){
 CHECK(argc==2);SetUnhandledExceptionFilter(fixture::exceptionReport);
 nativeImage=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);CHECK(nativeImage&&dying_light::runtime::validateGameIdentity(nativeImage));
 for(auto item:{std::pair<unsigned,const char*>{997,"misc_cigarettes"},{998,"misc_coffee"},{999,"misc_cosmetics"},
      {1002,"misc_jewels"},{1003,"misc_pouch"}})
 run("boxed valuable uses native query, copy and inventory add exactly once",[item]{
  World w;NativeBox box(w);selectedObjects={w.target,0,0};selectedCount=1;
  const auto desc=w.descriptor(6,0x1557e68,9,20,198,item.second);w.field(desc,0x58,item.first);
  const auto bucket=w.game.get<std::uintptr_t>(0x1d0b2f0+0x68),entries=w.allocate((item.first+1)*8);
  w.field(bucket-0x20,0,-2);w.field(bucket-0x18,0,entries);w.field(bucket-0x10,0,item.first+1);w.field(entries,item.first*8,desc);
  w.sitem(w.target+0x330,desc,1);w.field(w.net,0,w.game.base+0x1728ac8);w.game.put(0x1728ac8+0x68,w.game.base+0xcd5280);
  const auto before=g_success.load();for(unsigned n=0;n<4;++n)tick(0.25f);
  CHECK(w.fixtureAdds==1 && w.fixtureConsumers==1 && disabledItems==1 && copyCalls==1 && g_success.load()==before+1);
 });
 constexpr const char* snacks[] = {"Cons_Baklava", "Cons_Burger", "Cons_Cookies", "Cons_DriedFruits", "Cons_EnergyBar",
                                   "Cons_Halva", "Cons_Nuts", "Cons_Pita", "Cons_Sweets"};
 enum class FoodCase { Fridge, Spawner, GateDenied, Event, Rejected, FridgeStillPresent, SpawnerStillPresent, Respawn };
 for (auto scenario : {FoodCase::Fridge, FoodCase::Spawner, FoodCase::GateDenied, FoodCase::Event,
                       FoodCase::Rejected, FoodCase::FridgeStillPresent, FoodCase::SpawnerStillPresent, FoodCase::Respawn}) {
  for (unsigned index = 0; index < std::size(snacks); ++index) {
   if (scenario != FoodCase::Fridge && index != 5) continue;
   run("single-use fridge snacks respect native pickup and never replay", [&, scenario, index] {
    World current;
    NativeBox box(current);
    const bool event = scenario == FoodCase::Event;
    const bool remains = scenario == FoodCase::FridgeStillPresent || scenario == FoodCase::SpawnerStillPresent;
    const bool respawns = scenario == FoodCase::Respawn;
    const bool placed = scenario == FoodCase::Spawner || scenario == FoodCase::SpawnerStillPresent || respawns;
    const auto id = event ? 3081u : 260u + index;
    const auto name = event ? "Cons_Halva_Event" : snacks[index];
    const auto descriptor = current.descriptor(6, event ? 0x1557e68 : 0x1558cb0, event ? 9 : 2, event ? 20 : 7, 99, name);
    current.field(descriptor, 0x58, id);
    current.field(descriptor, 0x254, std::uint8_t{1});
    const auto pool = current.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
    const auto entries = current.allocate((id + 1) * 8);
    current.field(pool - 0x20, 0, -2);
    current.field(pool - 0x18, 0, entries);
    current.field(pool - 0x10, 0, id + 1);
    current.field(entries, id * 8, descriptor);
    current.field(current.net, 0, current.game.base + 0x1728ac8);
    if (placed) {
      spawnerObj = current.allocate(0x500);
      identity(current, spawnerObj, kItemSpawnerRandomIndex, 45);
      current.field(spawnerObj, 0x1a0, current.game.base + 0x1546ae0);
      current.field(spawnerObj, 0x1a8, std::uint8_t{1});
      current.field(spawnerObj, 0x1b0, std::uint8_t{1});
      if (respawns || remains) current.field(spawnerObj, 0x458, 60.0f);
    }
    const auto object = placed ? spawnerObj : current.target;
    current.sitem(object + (placed ? 0x380 : 0x330), descriptor, 1);
    selectedObjects = {object, 0, 0};
    selectedCount = 1;
    capacityAllows = scenario != FoodCase::GateDenied;
    partialAdd = scenario == FoodCase::Rejected;
    g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&useSnack));
    if (remains) g_consumerOverride.store(&consumeWithoutRemoval);
    const auto confirmed = g_success.load(), blocked = g_capacitySkips.load();
    if (respawns) {
      tick();
      CHECK(current.fixtureAdds == 1 && g_success.load() == confirmed + 1 && current.field<std::uint8_t>(object, 0x47d) == 1);
      current.field(object, 0x47d, std::uint8_t{0});
      current.field(object, 0x1b0, std::uint8_t{1});
    }
    for (unsigned scan = 0; scan < 4; ++scan) tick();
    if (scenario == FoodCase::Event || scenario == FoodCase::GateDenied) {
      CHECK(current.fixtureConsumers == 0 && current.fixtureAdds == 0 && g_success.load() == confirmed);
    } else if (scenario == FoodCase::Rejected) {
      // Native AddCore returned 0 and object stayed untaken -> backs off after 1 attempt with zero spam.
      CHECK(current.fixtureConsumers == 1 && current.fixtureAdds == 1 && g_success.load() == confirmed);
      CHECK(g_capacitySkips.load() > blocked && current.field<std::uint8_t>(object, placed ? 0x47d : 0x400) == 0);
    } else if (remains) {
      // AddCore returned non-zero (healed), so confirmed once and never replayed despite object not clearing.
      CHECK(current.fixtureConsumers == 1 && current.fixtureAdds == 1 && g_success.load() == confirmed + 1);
    } else {
      const unsigned expected = respawns ? 2u : 1u;
      CHECK(current.fixtureConsumers == expected && current.fixtureAdds == expected);
      CHECK(g_success.load() == confirmed + expected && disabledItems == expected);
      CHECK(current.field<std::uint8_t>(object, placed ? 0x47d : 0x400) == 1);
    }
    CHECK(current.field<std::uint32_t>(current.net, 0x48) == 0);
   });
  }
 }
 for(unsigned scenario=0;scenario<4;++scenario)run("medkit 463 picks up via native query, merges stack, and backs off when full",[scenario]{
  World w;NativeBox box(w);selectedObjects={w.target,0,0};selectedCount=1;
  const auto med=w.descriptor(6,0x1558cb0,2,7,4,"medkit");w.field(med,0x58,463u);w.field(med,0x78,0xf0000207u);
  const auto bucket=w.game.get<std::uintptr_t>(0x1d0b2f0+0x68), entries=w.allocate(464*8);
  w.field(bucket-0x20,0,-2);w.field(bucket-0x18,0,entries);w.field(bucket-0x10,0,464u);w.field(entries,463*8,med);
  w.sitem(w.target+0x330,med,1);w.field(w.net,0,w.game.base+0x1728ac8);w.field(w.net,0x58,1);
  w.field(med,0x254,std::uint8_t{0});
  std::uintptr_t existingItem=0;
  if(scenario>=1){
    existingItem=w.allocate(0x140);const auto data=w.allocate(8);
    w.sitem(existingItem+0x40,med,scenario==1?3:4);
    w.field(data,0,existingItem);w.field(w.net,0x40,data);w.field(w.net,0x48,1u);w.field(w.net,0x4c,1u);
    g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&mergeMedkit));
  }
  if(scenario==2)capacityAllows=false; // native CanAdd returns false -> Query==23 -> 0 Consumer calls
  if(scenario==3)refuseConsumer=true;  // Query==1 yet Consumer refuses -> 1 call then Blocked until stack drops
  const auto success=g_success.load(), skips=g_capacitySkips.load();
  for(unsigned i=0;i<4;++i)tick(0.25f);
  if(scenario==0 || scenario==1){
    CHECK(w.fixtureAdds==1 && w.fixtureConsumers==1 && g_success.load()==success+1 && disabledItems==1);
    const auto item=w.field<std::uintptr_t>(w.field<std::uintptr_t>(w.net,0x40),0);
    CHECK(w.field<unsigned>(w.net,0x48)==1 && w.field<int>(item,0x40)==(scenario==1?4:1));
  }else if(scenario==2){
    CHECK(w.fixtureAdds==0 && w.fixtureConsumers==0 && disabledItems==0 && g_success.load()==success);
  }else{
    CHECK(w.fixtureConsumers==1 && w.fixtureAdds==0 && g_capacitySkips.load()>skips);
    refuseConsumer=false;
    w.field(existingItem,0x40,3); // Using 1 medkit changes inventoryFingerprint -> immediate resume!
    tick(0.25f);
    CHECK(w.fixtureConsumers==2 && w.fixtureAdds==1 && g_success.load()==success+1);
    CHECK(w.field<int>(existingItem,0x40)==4 && disabledItems==1);
  }
 });
 for(bool closed:{false,true})run("original CI copy/wrapper and opened box provide two independent material receipts",[closed]{
  World w;NativeBox box(w,closed);const auto successes=g_success.load(),opened=g_boxesOpened.load();
  if(closed){tick();CHECK(opens==1&&visuals==1); }
  for(unsigned n=0;n<8;++n)tick();
  CHECK(g_success.load()==successes+2&&w.fixtureAdds==2&&disabledItems==2&&copyCalls==2);
  CHECK(w.field<std::int32_t>(parentBox,0x338)==1&&g_boxesOpened.load()==opened+(closed?1:0));
  CHECK(visuals==(closed?1u:0u)&&opens==(closed?1u:0u));
  CHECK(w.field<std::int32_t>(w.target,0x330)==1&&w.field<std::uint8_t>(w.target,0x400)==1);
  CHECK(w.field<std::uint32_t>(w.net,0x48)==2);for(unsigned n=0;n<8;++n)tick();CHECK(w.fixtureAdds==2);
 });
 for(unsigned fault=0;fault<9;++fault)run("closed locked disabled mismatched or special box items never consume",[fault]{
  World w;NativeBox box(w);selectedObjects={w.target,childTwo,0};selectedCount=1;
  switch(fault){case 0:w.field(parentBox,0x338,2);break;case 1:w.field(parentBox,0x338,10);break;
   case 2:w.field(w.target,0x400,std::uint8_t{1});break;case 3:w.field(w.target,0x1b0,std::uint8_t{0});break;
   case 4:w.field(listOne-0x20,0,w.target+0x60);break;case 5:w.field(listTwo,0,listOne);break;
   case 6:w.field(w.target,0x240,1);break;case 7:w.field(parentBox,0x1c8,std::uintptr_t{1});w.field(parentBox,0x1d0,w.player+16);break;
   case 8:capacityAllows=false;break;}
  const auto count=g_submitted.load();tick();tick();CHECK(w.fixtureConsumers==0&&w.fixtureAdds==0&&g_submitted.load()==count);
 });
 run("locked parent never opens or activates its children",[]{World w;NativeBox box(w,true);w.field(parentBox,0x338,10);tick();tick();CHECK(!opens&&!visuals&&!w.fixtureConsumers&&!w.fixtureAdds);});
 run("closed complex box opens and collects both children with zero 0x29a450 slow lookups", [] {
   World current; NativeBox box(current, true);
   selectedObjects = {parentBox, 0, 0}; selectedCount = 1;
   current.field(current.player, 0x14a0, std::uintptr_t{0});
   current.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&boxPosition));
   current.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowBoxLookup));
   targetDistance = 4.9f;
   boxLookups = {};
   const auto before = pickupHookDiagnostics();
   for (unsigned frame = 0; frame < 4; ++frame) tick();
   CHECK(opens == 1 && visuals == 1 && g_boxesOpened.load() == before.boxesOpened + 1);
   CHECK(current.fixtureAdds == 2 && g_success.load() == before.successfulReceipts + 2);
   CHECK(boxLookups[0] == 0 && boxLookups[1] == 0 && boxLookups[2] == 0);
 });
 run("box out of range, locked, or inherited never opens or leaks history", [] {
   World current; NativeBox box(current, true);
   selectedObjects = {parentBox, 0, 0}; selectedCount = 1;
   current.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&boxPosition));
   current.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowBoxLookup));
   boxLookups = {};
   targetDistance = 10.1f;
   tick();
   CHECK(!opens && !g_historyCount && !current.field<std::uintptr_t>(parentBox, 0x60));
   targetDistance = 2.23f;
   current.field(parentBox, 0x338, 10);
   tick(); tick();
   CHECK(!opens && !current.fixtureConsumers && !current.fixtureAdds);
   current.field(parentBox, 0x338, 2);
   current.field(parentBox, 0x240, 1);
   tick(); tick();
   CHECK(!opens && !current.fixtureConsumers && !current.fixtureAdds && !g_historyCount);
   CHECK(boxLookups[0] == 0 && boxLookups[1] == 0 && boxLookups[2] == 0);
 });
 run("box with destroyed owner or mismatched back-reference never opens", [] {
   World current; NativeBox box(current, true);
   selectedObjects = {parentBox, 0, 0}; selectedCount = 1;
   current.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowBoxLookup));
   boxLookups = {};
   const auto owner = current.field<std::uintptr_t>(parentBox, 0x48);
   current.field(owner, 0x20, parentBox + 0x30);
   tick();
   current.field(owner, 0x20, parentBox + 0x28);
   current.field(owner, 0x40, std::uint64_t{1} << 33);
   tick(); tick();
   CHECK(!opens && !current.fixtureConsumers && !current.fixtureAdds);
   CHECK(boxLookups[0] == 0 && boxLookups[1] == 0);
 });
 run("opening discovers children absent from the radius snapshot",[]{
  World w;NativeBox box(w,true);selectedObjects={parentBox,0,0};selectedCount=1;auto success=g_success.load();
  tick();CHECK(opens==1&&visuals==1);
  for(unsigned i=0;i<10;++i)tick();
  CHECK(w.fixtureAdds==2&&g_success.load()==success+2&&w.field<std::int32_t>(parentBox,0x338)==1);
 });
 run("full inventory keeps visible unclaimed items and open lid without HUD spam",[]{
  World w;NativeBox box(w);selectedObjects={w.target,0,0};selectedCount=1;
  // Case 1: native CanAdd denies -> Query==23 -> zero Consumer calls.
  capacityAllows=false;
  tick();tick();CHECK(!w.fixtureConsumers&&w.field<std::uint8_t>(w.target,0x400)==0&&w.field<std::int32_t>(parentBox,0x338)==1);
  // Case 2: Query==1 passes yet AddCore refuses (returns 0, untaken) -> backs off after 1 attempt until inventory changes.
  capacityAllows=true;partialAdd=true;
  for(unsigned n=0;n<4;++n)tick();
  CHECK(w.fixtureConsumers==1&&w.fixtureAdds==1&&w.field<std::uint8_t>(w.target,0x400)==0&&w.field<std::int32_t>(parentBox,0x338)==1);
  partialAdd=false;w.field(w.net,0x58,std::int32_t{8}); // Backpack capacity changes -> immediate pickup!
  tick();tick();CHECK(w.fixtureConsumers==2&&w.fixtureAdds==2&&w.field<std::uint8_t>(w.target,0x400)==1);
 });
 for(int initial:{2,10})run("ordinary Container follows Open then Take while locked Container stays untouched",[initial]{
  World w;prepare(w);selectClass(w,2);enumerateBody=true;w.field(w.target,0x50,std::uint8_t{1});w.field(w.target,0x338,initial);
  w.game.jump(kClasses[2].query,reinterpret_cast<std::uintptr_t>(&simpleBoxQuery));w.game.jump(kClasses[2].gate,reinterpret_cast<std::uintptr_t>(&simpleBoxGate));
  g_consumerOverride.store(&simpleBoxConsumer);
  const auto opened=g_boxesOpened.load(),success=g_success.load();tick();tick();
  CHECK(g_boxesOpened.load()==opened+(initial==2?1:0));
  tick();tick();CHECK(g_success.load()==success+(initial==2?1:0)&&w.fixtureAdds==(initial==2?1u:0u));
  CHECK(w.field<std::int32_t>(w.target,0x338)==(initial==2?1:10));
 });
 run("delayed ordinary box rechecks its own payload after disappearing from the range query", [] {
   World w; prepare(w); selectClass(w, 2); enumerateBody = true;
   w.field(w.target, 0x50, std::uint8_t{1}); w.field(w.target, 0x338, 2);
   w.game.jump(kClasses[2].query, reinterpret_cast<std::uintptr_t>(&simpleBoxQuery));
   w.game.jump(kClasses[2].gate, reinterpret_cast<std::uintptr_t>(&simpleBoxGate));
   g_consumerOverride.store(&delayedSimpleConsumer);
   const auto success = g_success.load(), opened = g_boxesOpened.load();
   tick(); CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 0);
   w.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&emptyRadius));
   tick(); CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 0);
   w.field(w.target, 0x338, 1);
   tick(); tick();
   CHECK(w.fixtureConsumers == 2 && w.fixtureAdds == 1 && g_success.load() == success + 1);
   CHECK(g_boxesOpened.load() == opened + 1);
   pruneActiveBoxes(); CHECK(g_activeBoxCount == 0);
 });
 run("multi-attempt delayed ordinary box resets attempts on state 1 and still collects loot", [] {
   World w; prepare(w); selectClass(w, 2); enumerateBody = true;
   w.field(w.target, 0x50, std::uint8_t{1}); w.field(w.target, 0x338, 2);
   w.game.jump(kClasses[2].query, reinterpret_cast<std::uintptr_t>(&simpleBoxQuery));
   w.game.jump(kClasses[2].gate, reinterpret_cast<std::uintptr_t>(&simpleBoxGate));
   g_consumerOverride.store(&delayedSimpleConsumer);
   const auto success = g_success.load(), opened = g_boxesOpened.load();
   TargetIdentity key{w.target, &kClasses[2], 0};
   CHECK(entityLocalId(w.target, key.localId));
   for (unsigned attempt = 1; attempt <= kMaximumAttempts; ++attempt) {
     tick();
     auto* rec = targetHistory(key, g_budget.identity, false);
     CHECK(rec && rec->state == EntityState::Opening && rec->attempts == attempt);
     rec->aux -= 250u; // expire 200ms open retry cooldown
   }
   CHECK(w.fixtureConsumers == kMaximumAttempts && w.fixtureAdds == 0);
   w.field(w.target, 0x338, 1);
   tick();
   auto* rec = targetHistory(key, g_budget.identity, false);
   CHECK(rec && rec->done() && rec->attempts == 0);
   CHECK(w.fixtureAdds == 1 && g_success.load() == success + 1 && g_boxesOpened.load() == opened + 1);
   pruneActiveBoxes(); CHECK(g_activeBoxCount == 0);
 });
 run("opened single-slot container releases ActiveBox when payload is rejected or capacity blocked", [] {
   for (bool blockedCase : {false, true}) {
     World w; prepare(w); selectClass(w, 2); enumerateBody = true;
     w.field(w.target, 0x50, std::uint8_t{1}); w.field(w.target, 0x338, 2);
     if (!blockedCase) w.field(w.target, 0x3a8, std::uintptr_t{0}); // empty non-trash container
     w.game.jump(kClasses[2].query, reinterpret_cast<std::uintptr_t>(&simpleBoxQuery));
     w.game.jump(kClasses[2].gate, reinterpret_cast<std::uintptr_t>(&simpleBoxGate));
     g_consumerOverride.store(blockedCase ? +[](void*, void* object, const void* context) {
       ++world->fixtureConsumers;
       if (simpleBoxQuery(object, context) == 6) world->field(reinterpret_cast<std::uintptr_t>(object), 0x338, 1);
       // Simulate bag full refusal on take (no AddCore, state stays 1).
     } : &simpleBoxConsumer);
     tick();
     CHECK(w.field<std::int32_t>(w.target, 0x338) == 1);
     pruneActiveBoxes(); CHECK(g_activeBoxCount == 0);
   }
 });
 run("delayed child visibility activation on an open complex box triggers immediate pickup", [] {
   World w; NativeBox box(w, true); selectedObjects = {parentBox, 0, 0}; selectedCount = 1;
   for (auto obj : {w.target, childTwo}) {
     w.field(obj, 0x1a8, std::uint8_t{0});
     w.field(obj, 0x1b0, std::uint8_t{0});
   }
   w.game.put(0x165a950 + 0x640, reinterpret_cast<std::uintptr_t>(&nothing));
   const auto success = g_success.load();
   tick(); CHECK(w.field<std::int32_t>(parentBox, 0x338) == 1 && w.fixtureAdds == 0);
   w.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&emptyRadius));
   tick(); CHECK(w.fixtureAdds == 0);
   for (auto obj : {w.target, childTwo}) {
     w.field(obj, 0x400, std::uint8_t{0});
     w.field(obj, 0x1a8, std::uint8_t{1});
     w.field(obj, 0x1b0, std::uint8_t{1});
   }
   tick(); CHECK(w.fixtureAdds == 2 && g_success.load() == success + 2);
 });
 // Desk/table/shelf items placed in maps are ItemSpawner and ItemSpawnerRandom.
 struct SpawnerItemSpec { std::size_t clsIdx; std::uintptr_t descTable; std::int32_t type, cat, maxStack; const char* name; };
 for (const auto spec : {
     SpawnerItemSpec{kItemSpawnerIndex, 0x1551ae0, 5, 18, 999999, "Craft_PowerCable"},
     SpawnerItemSpec{kItemSpawnerIndex, 0x1551ae0, 5, 18, 999999, "Craft_MetalPart"},
     SpawnerItemSpec{kItemSpawnerIndex, 0x155d910, 36, 8, 99, "Throwable_ThrowingKnifeAGen"},
     SpawnerItemSpec{kItemSpawnerRandomIndex, 0x1551ae0, 5, 18, 999999, "Craft_PowerCable"},
 }) run("native ItemSpawner and ItemSpawnerRandom desk items pick up cleanly once", [spec] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, spec.clsIdx, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto desc = w.descriptor(6, spec.descTable, spec.type, spec.cat, spec.maxStack, spec.name);
   std::uintptr_t pool = 0, data = 0; CHECK(readField(w.game.base + 0x1d0b2f0, 0x68, pool) && readField(pool - 0x18, 0, data));
   w.field(pool - 0x10, 0, std::uint32_t{7}); w.field(data, 6 * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 1);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1});
   w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0});
   w.field(spawnerObj, 0x240, std::int32_t{0});
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   const auto before = g_success.load();
   tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && disabledItems == 1 && copyCalls == 1);
   CHECK(w.field<std::uint8_t>(spawnerObj, 0x47d) == 1 && g_success.load() == before + 1);
   for (unsigned n = 0; n < 4; ++n) tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1);
 });
 for (unsigned fault = 0; fault < 6; ++fault) run("taken, hidden, disabled, inactive, inherited, or challenge spawners stay untouched", [fault] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto desc = w.descriptor(6, 0x1551ae0, 5, 18, 999999, "Craft_PowerCable");
   std::uintptr_t pool = 0, data = 0; CHECK(readField(w.game.base + 0x1d0b2f0, 0x68, pool) && readField(pool - 0x18, 0, data));
   w.field(pool - 0x10, 0, std::uint32_t{7}); w.field(data, 6 * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 1);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1});
   w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0});
   w.field(spawnerObj, 0x240, std::int32_t{0});
   switch (fault) {
     case 0: w.field(spawnerObj, 0x47d, std::uint8_t{1}); break;
     case 1: w.field(spawnerObj, 0x1a8, std::uint8_t{0}); break;
     case 2: w.field(spawnerObj, 0x1b0, std::uint8_t{0}); break;
     case 3: w.field(spawnerObj, 0x50, std::uint8_t{0}); break;
     case 4: w.field(spawnerObj, 0x240, std::int32_t{1}); break;
     case 5: w.field(spawnerObj, 0, w.game.base + 0x171ea00); break; // ChallengeItemSpawner
   }
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   const auto submitted = g_submitted.load();
   tick(); tick();
   CHECK(w.fixtureConsumers == 0 && w.fixtureAdds == 0 && g_submitted.load() == submitted);
 });
 run("ComplexContainerArea opens and collects both ContainerItem children", [] {
   World w; NativeBox box(w, true);
   const auto& area = kClasses[kComplexContainerAreaIndex];
   w.field(parentBox, 0, w.game.base + area.primary);
   w.field(parentBox, 0x18, w.game.base + area.control);
   w.field(parentBox, 0x28, w.game.base + area.igs);
   w.field(parentBox, 0x58, w.game.base + area.shared);
   selectedObjects = {parentBox, 0, 0}; selectedCount = 1;
   const auto success = g_success.load(), opened = g_boxesOpened.load();
   tick(); CHECK(opens == 1 && visuals == 1 && g_boxesOpened.load() == opened + 1);
   for (unsigned i = 0; i < 6; ++i) tick();
   CHECK(w.fixtureAdds == 2 && g_success.load() == success + 2 && w.field<std::int32_t>(parentBox, 0x338) == 1);
 });
 for (const int beforeAmmo : {0, 690, 691, 700, 719, 720}) run("Ammo packs top up partial space natively and back off when completely full", [beforeAmmo] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto bullet = w.descriptor(6, 0x154e0b8, 119, 4, 720, "Bullet_Rifle");
   w.field(bullet, 0x58, std::uint32_t{23}); w.field(bullet, 0x84, std::int32_t{720});
   const auto ammoDesc = w.descriptor(7, 0x154c3b0, 4, 0, 30, "Ammo_RifleSmall");
   w.field(ammoDesc, 0x58, std::uint32_t{22}); w.field(ammoDesc, 0x190, bullet);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(32 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{32});
   w.field(entries, 22 * 8, ammoDesc); w.field(entries, 23 * 8, bullet);
   w.game.put(0x154e0b8 + 0x268, w.game.base + 0x725ef0);
   for (auto spec : {std::pair<unsigned, unsigned>{0x7114a0, 0xa0}, {0x74aac0, 14}, {0x74ab60, 14},
                     {0x74ab70, 14}, {0x70c200, 24}, {0x70c220, 12}, {0x70c1f0, 5}})
     nativeCode(w, spec.first, spec.second);
   w.game.put(0x1563750 + 0x138, w.game.base + 0x74aac0);
   w.game.put(0x1563750 + 0x1b8, w.game.base + 0x74ab70);
   w.game.put(0x1563750 + 0x1c0, w.game.base + 0x74ab60);
   w.game.put(0x154c3b0 + 0x138, w.game.base + 0x70c200);
   ammoWallet = w.allocate(0x80);
   const auto row = w.allocate(16);
   w.field(row, 0, std::uint32_t{23}); w.field(row, 4, std::int32_t{beforeAmmo}); w.field(row, 8, std::uintptr_t{0});
   w.field(ammoWallet, 0, w.game.base + 0x1728458);
   w.field(ammoWallet, 0x40, row); w.field(ammoWallet, 0x48, std::uint32_t{1}); w.field(ammoWallet, 0x4c, std::uint32_t{1});
   w.field(w.aggregate, GameLayout::inventoryWalletsOffset + GameLayout::ammoWalletIndex * sizeof(std::uintptr_t), ammoWallet);
   const std::array<std::int32_t, 4> order{0, 8, static_cast<std::int32_t>(GameLayout::ammoWalletIndex), 3};
   const auto route = w.allocate(order.size() * 4);
   w.game.copy(route - w.game.base, order.data(), order.size() * 4);
   w.field(w.aggregate, 0x90, route); w.field(w.aggregate, 0x98, std::uint32_t{4});
   ammoBulletId = 23; ammoCapacity = 720;
   g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addAmmoBox));
   w.sitem(spawnerObj + 0x380, ammoDesc, 30);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   const bool hasRoom = beforeAmmo < 720;
   capacityAllows = hasRoom;
   const int expectedAfter = beforeAmmo + 30 > 720 ? 720 : beforeAmmo + 30;
   const auto success = g_success.load();
   for (unsigned n = 0; n < 4; ++n) tick();
   CHECK(w.fixtureAdds == unsigned(hasRoom) && w.fixtureConsumers == unsigned(hasRoom));
   CHECK(disabledItems == unsigned(hasRoom) && w.field<std::uint8_t>(spawnerObj, 0x47d) == std::uint8_t(hasRoom));
   CHECK(g_success.load() == success + unsigned(hasRoom));
   CHECK(w.field<std::int32_t>(row, 4) == (hasRoom ? expectedAfter : beforeAmmo));
   if (!hasRoom) {
     // Firing 1 round makes room: native CanAdd now passes and tops back up to 720.
     w.field(row, 4, 719); capacityAllows = true;
     tick(); tick();
     CHECK(w.fixtureConsumers == 1 && w.field<int>(row, 4) == 720 && w.field<std::uint8_t>(spawnerObj, 0x47d) == 1);
   }
 });
 run("Ammo refusal at full cap backs off with zero spam and resumes after firing 1 shot", [] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto bullet = w.descriptor(6, 0x154e0b8, 119, 4, 90, "Bullet_Pistol");
   w.field(bullet, 0x58, std::uint32_t{25}); w.field(bullet, 0x84, std::int32_t{90});
   const auto ammoDesc = w.descriptor(7, 0x154c3b0, 4, 0, 99, "Ammo_PistolBig");
   w.field(ammoDesc, 0x58, std::uint32_t{24}); w.field(ammoDesc, 0x190, bullet);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(32 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{32});
   w.field(entries, 24 * 8, ammoDesc); w.field(entries, 25 * 8, bullet);
   w.game.put(0x154e0b8 + 0x268, w.game.base + 0x725ef0);
   for (auto spec : {std::pair<unsigned, unsigned>{0x7114a0, 0xa0}, {0x74aac0, 14}, {0x74ab60, 14},
                     {0x74ab70, 14}, {0x70c200, 24}, {0x70c220, 12}, {0x70c1f0, 5}})
     nativeCode(w, spec.first, spec.second);
   w.game.put(0x1563750 + 0x138, w.game.base + 0x74aac0);
   w.game.put(0x1563750 + 0x1b8, w.game.base + 0x74ab70);
   w.game.put(0x1563750 + 0x1c0, w.game.base + 0x74ab60);
   w.game.put(0x154c3b0 + 0x138, w.game.base + 0x70c200);
   ammoWallet = w.allocate(0x80);
   const auto row = w.allocate(16);
   w.field(row, 0, std::uint32_t{25}); w.field(row, 4, std::int32_t{90}); w.field(row, 8, std::uintptr_t{0});
   w.field(ammoWallet, 0, w.game.base + 0x1728458);
   w.field(ammoWallet, 0x40, row); w.field(ammoWallet, 0x48, std::uint32_t{1}); w.field(ammoWallet, 0x4c, std::uint32_t{1});
   w.field(w.aggregate, GameLayout::inventoryWalletsOffset + GameLayout::ammoWalletIndex * sizeof(std::uintptr_t), ammoWallet);
   ammoBulletId = 25; ammoCapacity = 90;
   g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addAmmoBox));
   w.sitem(spawnerObj + 0x380, ammoDesc, 30);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   refuseConsumer = true;
   const auto success = g_success.load(), skips = g_capacitySkips.load();
   for (unsigned n = 0; n < 4; ++n) tick();
   CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 0 && g_success.load() == success && g_capacitySkips.load() > skips);
   // Firing 1 shot (90 -> 89) changes ammo fingerprint -> immediately resumes and tops up to 90.
   refuseConsumer = false; w.field(row, 4, std::int32_t{89});
   tick(); tick();
   CHECK(w.fixtureConsumers == 2 && w.fixtureAdds == 1 && g_success.load() == success + 1);
   CHECK(w.field<std::int32_t>(row, 4) == 90 && w.field<std::uint8_t>(spawnerObj, 0x47d) == 1);
 });
 enum class RespawnCase { Observed, Away, OneShot, NoRemoval };
 for (const auto scenario : {RespawnCase::Observed, RespawnCase::Away, RespawnCase::OneShot, RespawnCase::NoRemoval})
 run("respawning ItemSpawner re-collects only after observing taken then respawned", [scenario] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto desc = w.descriptor(6, 0x1551ae0, 5, 18, 999999, "Craft_PowerCable");
   std::uintptr_t pool = 0, data = 0; CHECK(readField(w.game.base + 0x1d0b2f0, 0x68, pool) && readField(pool - 0x18, 0, data));
   w.field(pool - 0x10, 0, std::uint32_t{7}); w.field(data, 6 * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 1);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   if (scenario != RespawnCase::OneShot) w.field(spawnerObj, 0x458, 60.0f);
   if (scenario == RespawnCase::NoRemoval) g_consumerOverride.store(&consumeWithoutRemoval);
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   const auto before = g_success.load();
   tick(); CHECK(w.fixtureAdds == 1 && g_success.load() == before + 1);
   CHECK(w.field<std::uint8_t>(spawnerObj, 0x47d) == (scenario != RespawnCase::NoRemoval));
   if (scenario != RespawnCase::Away) { tick(); CHECK(w.fixtureAdds == 1); }
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   const bool canRepeat = scenario == RespawnCase::Observed || scenario == RespawnCase::Away;
   for (unsigned scan = 0; scan < 4; ++scan) tick();
   CHECK(w.fixtureAdds == 1u + canRepeat && g_success.load() == before + 1 + canRepeat);
   CHECK(w.field<std::uint8_t>(spawnerObj, 0x47d) == canRepeat);
 });
 struct CollectableSpec { std::uintptr_t table; std::int32_t type; std::uint32_t id; const char* name; };
 for (const auto spec : {
     CollectableSpec{0x15538d0, 56, 701u, "Craftplan_Dev1"},
     CollectableSpec{0x1550c80, 130, 702u, "Collectable_Zombiestatue_51"},
     CollectableSpec{0x1550c80, 51, 703u, "Collectable_Note_01"},
     CollectableSpec{0x1550c80, 131, 704u, "Collectable_Flag_01"},
 }) run("native CollectableObject collects world blueprints, statues, notes, and flags once via 0xbb9720 state receipt", [spec] {
   World w; NativeBox box(w);
   collectableObj = w.allocate(0x400);
   identity(w, collectableObj, kCollectableObjectIndex, 46);
   const auto desc = w.descriptor(6, spec.table, spec.type, 6, 1, spec.name);
   w.field(desc, 0x58, spec.id);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(720 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{720});
   w.field(entries, static_cast<std::uintptr_t>(spec.id) * 8, desc);
   w.field(collectableObj, 0x1a8, std::uint8_t{1}); w.field(collectableObj, 0x1b0, std::uint8_t{1});
   w.field(collectableObj, 0x240, std::int32_t{0}); w.field(collectableObj, 0x330, static_cast<std::int32_t>(spec.id));
   selectedObjects = {collectableObj, 0, 0}; selectedCount = 1;
   const auto before = g_success.load();
   for (unsigned n = 0; n < 4; ++n) tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && disabledItems == 1);
   CHECK(g_success.load() == before + 1);
   CHECK(w.field<std::uint32_t>(w.state, 0x48) == 1u);
   CHECK(w.field<std::uint8_t>(collectableObj, 0x1a8) == 0);
 });
 for (unsigned fault = 0; fault < 6; ++fault) run("already-owned, hidden, disabled, custom-sound, negative-id, or non-ordinary CollectableObject stays untouched", [fault] {
   World w; NativeBox box(w);
   collectableObj = w.allocate(0x400);
   identity(w, collectableObj, kCollectableObjectIndex, 46);
   const std::int32_t type = fault == 5 ? 55 : 56;
   const std::uintptr_t table = fault == 5 ? 0x1550c80 : 0x15538d0;
   const auto desc = w.descriptor(6, table, type, 6, 1, "Craftplan_Dev1");
   w.field(desc, 0x58, 701u);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(720 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{720});
   w.field(entries, 701u * 8, desc);
   w.field(collectableObj, 0x1a8, std::uint8_t{1}); w.field(collectableObj, 0x1b0, std::uint8_t{1});
   w.field(collectableObj, 0x240, std::int32_t{0}); w.field(collectableObj, 0x330, std::int32_t{701});
   switch (fault) {
     case 0: {
       const auto rows = w.allocate(8); StateRow row{}; row.id = 701u; row.flag4 = 0; row.flag5 = 1;
       w.field(rows, 0, row); w.field(w.state, 0x40, rows); w.field(w.state, 0x48, 1u); w.field(w.state, 0x4c, 1u);
       break;
     }
     case 1: w.field(collectableObj, 0x1a8, std::uint8_t{0}); break;
     case 2: w.field(collectableObj, 0x1b0, std::uint8_t{0}); break;
     case 3: w.field(collectableObj, 0x240, std::int32_t{5}); break;
     case 4: w.field(collectableObj, 0x330, std::int32_t{-1}); break;
     case 5: break;
   }
   selectedObjects = {collectableObj, 0, 0}; selectedCount = 1;
   const auto submitted = g_submitted.load();
   tick(); tick();
   CHECK(w.fixtureConsumers == 0 && w.fixtureAdds == 0 && g_submitted.load() == submitted);
 });
 for (const int scenario : {0, 1, 2}) run("empty-magazine Firearm_RifleAGen picks up cleanly while full bag and non-firearm count 0 stay rejected", [scenario] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const bool isFirearm = scenario != 2;
   const auto desc = isFirearm
       ? w.descriptor(6, 0x1554f30, 18, 1, 1, "Firearm_RifleAGen")
       : w.descriptor(6, 0x1551ae0, 5, 18, 999999, "Craft_PowerCable");
   const std::uint32_t id = isFirearm ? 444u : 500u;
   w.field(desc, 0x58, id);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(512 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{512});
   w.field(entries, id * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 0);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   w.field(w.net, 0, w.game.base + 0x1728b70);
   w.field(w.net, 0x58, std::int32_t{scenario == 1 ? 1 : 2});
   if (isFirearm) {
     const auto existing = w.allocate(0x140), rows = w.allocate(8);
     w.sitem(existing + 0x40, desc, 0);
     w.field(rows, 0, existing);
     w.field(w.net, 0x40, rows); w.field(w.net, 0x48, std::uint32_t{1}); w.field(w.net, 0x4c, std::uint32_t{1});
   }
   capacityAllows = scenario != 1;
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   const bool expectSuccess = scenario == 0;
   const auto success = g_success.load();
   for (unsigned n = 0; n < 4; ++n) tick();
   CHECK(w.fixtureAdds == unsigned(expectSuccess) && w.fixtureConsumers == unsigned(expectSuccess));
   CHECK(disabledItems == unsigned(expectSuccess) && w.field<std::uint8_t>(spawnerObj, 0x47d) == std::uint8_t(expectSuccess));
   CHECK(g_success.load() == success + unsigned(expectSuccess));
   if (scenario == 0) CHECK(w.field<std::uint32_t>(w.net, 0x48) == 2u);
 });
 // Shelf/standalone ItemSpawner boundary & O(1) identity coverage (zero 0x29a450 lookups, no crosshair).
 struct SpawnerBoundarySpec { std::uint32_t id; std::int32_t type, cat, maxStack; const char* name; float distance; };
 for (const auto spec : {
     SpawnerBoundarySpec{283u, 5, 18, 999999, "Craft_Nails", 4.9f},
     SpawnerBoundarySpec{291u, 5, 18, 999999, "Craft_String", 10.0f},
     SpawnerBoundarySpec{286u, 5, 18, 999999, "Craft_PowerCable", 4.9f},
     SpawnerBoundarySpec{460u, 127, 16, 999, "LockpickItem", 10.0f},
     SpawnerBoundarySpec{283u, 5, 18, 999999, "Craft_Nails", 10.01f},
     SpawnerBoundarySpec{460u, 127, 16, 999, "LockpickItem", 10.01f},
 }) run("O(1) identity collects standalone ItemSpawner within 5m once with zero 0x29a450 lookups and rejects 5.01m", [spec] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto desc = w.descriptor(6, 0x1557e68, spec.type, spec.cat, spec.maxStack, spec.name);
   w.field(desc, 0x58, spec.id);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(512 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{512});
   w.field(entries, spec.id * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 1);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   w.field(w.player, 0x14a0, std::uintptr_t{0}); // No crosshair focus required.
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   w.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&boxPosition));
   w.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowTargetLookup));
   targetDistance = spec.distance;
   slowTargetLookups = 0;
   const bool inside = spec.distance <= 10.0f;
   const auto before = g_success.load();
   for (unsigned frame = 0; frame < 4u; ++frame) tick();
   CHECK(w.fixtureAdds == unsigned(inside) && w.fixtureConsumers == unsigned(inside));
   CHECK(disabledItems == unsigned(inside) && w.field<std::uint8_t>(spawnerObj, 0x47d) == std::uint8_t(inside));
   CHECK(g_success.load() == before + unsigned(inside));
   CHECK(slowTargetLookups == 0u);
   if (inside) {
     CHECK(w.field<std::uint32_t>(w.net, 0x48) == 1u);
   } else {
     CHECK(g_historyCount == 0 && !w.field<std::uintptr_t>(spawnerObj, 0x60));
   }
 });
 enum class SpawnerFault { OutOfRange, LeftRadius, Destroyed, BadBackRef, AlreadyTaken, Occupied, InventoryFull };
 for (const auto fault : {SpawnerFault::OutOfRange, SpawnerFault::LeftRadius,
                          SpawnerFault::Destroyed, SpawnerFault::BadBackRef,
                          SpawnerFault::AlreadyTaken, SpawnerFault::Occupied,
                          SpawnerFault::InventoryFull})
 run("standalone ItemSpawner checks validity, range, state, occupancy, and capacity with zero 0x29a450 lookups", [fault] {
   World w; NativeBox box(w);
   spawnerObj = w.allocate(0x500);
   identity(w, spawnerObj, kItemSpawnerIndex, 45);
   std::array<unsigned char, 0xc0> blank{};
   w.game.copy(spawnerObj + 0x380 - w.game.base, blank.data(), blank.size());
   const auto desc = w.descriptor(6, 0x1557e68, 5, 18, 999999, "Craft_Nails");
   w.field(desc, 0x58, 283u);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(512 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{512});
   w.field(entries, 283u * 8, desc);
   w.sitem(spawnerObj + 0x380, desc, 1);
   w.field(spawnerObj, 0x1a0, w.game.base + 0x1546ae0);
   w.field(spawnerObj, 0x1a8, std::uint8_t{1}); w.field(spawnerObj, 0x1b0, std::uint8_t{1});
   w.field(spawnerObj, 0x47d, std::uint8_t{0}); w.field(spawnerObj, 0x240, std::int32_t{0});
   w.field(w.player, 0x14a0, std::uintptr_t{0});
   selectedObjects = {spawnerObj, 0, 0}; selectedCount = 1;
   w.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&boxPosition));
   w.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowTargetLookup));
   targetDistance = 3.0f;
   slowTargetLookups = 0;
   const auto owner = w.field<std::uintptr_t>(spawnerObj, 0x48);
   switch (fault) {
     case SpawnerFault::OutOfRange:
       targetDistance = 10.01f;
       break;
     case SpawnerFault::LeftRadius:
       targetDistance = 12.0f;
       w.engine.jump(0x299560, reinterpret_cast<std::uintptr_t>(&emptyRadius));
       break;
     case SpawnerFault::Destroyed:
       w.field(owner, 0x40, std::uint64_t{1} << 33);
       break;
     case SpawnerFault::BadBackRef:
       w.field(owner, 0x20, spawnerObj + 0x30);
       break;
     case SpawnerFault::AlreadyTaken:
       w.field(spawnerObj, 0x47d, std::uint8_t{1});
       w.field(spawnerObj, 0x1b0, std::uint8_t{0});
       break;
     case SpawnerFault::Occupied:
       w.field(spawnerObj, 0x1c8, std::uintptr_t{1});
       w.field(spawnerObj, 0x1d0, w.player + 16);
       break;
     case SpawnerFault::InventoryFull:
       capacityAllows = false;
       break;
   }
   tick(); tick();
   CHECK(w.fixtureConsumers == 0 && w.fixtureAdds == 0);
   if (fault != SpawnerFault::AlreadyTaken) CHECK(w.field<std::uint8_t>(spawnerObj, 0x47d) == 0);
   CHECK(g_historyCount == 0 && !w.field<std::uintptr_t>(spawnerObj, 0x60));
   CHECK(slowTargetLookups == 0u);
   if (fault == SpawnerFault::InventoryFull) {
     // Free space later and confirm pickup succeeds once.
     capacityAllows = true;
     tick(); tick();
     CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 1 && w.field<std::uint8_t>(spawnerObj, 0x47d) == 1);
     CHECK(slowTargetLookups == 0u);
   }
 });
 run("CollectableObject collects once with zero 0x29a450 slow lookups", [] {
   World w; NativeBox box(w);
   collectableObj = w.allocate(0x400);
   identity(w, collectableObj, kCollectableObjectIndex, 46);
   const auto desc = w.descriptor(6, 0x15538d0, 56, 6, 1, "Craftplan_Dev1");
   w.field(desc, 0x58, 701u);
   const auto bucket = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68), entries = w.allocate(720 * 8);
   w.field(bucket - 0x20, 0, -2); w.field(bucket - 0x18, 0, entries); w.field(bucket - 0x10, 0, std::uint32_t{720});
   w.field(entries, 701u * 8, desc);
   w.field(collectableObj, 0x1a8, std::uint8_t{1}); w.field(collectableObj, 0x1b0, std::uint8_t{1});
   w.field(collectableObj, 0x240, std::int32_t{0}); w.field(collectableObj, 0x330, std::int32_t{701});
   w.field(w.player, 0x14a0, std::uintptr_t{0});
   selectedObjects = {collectableObj, 0, 0}; selectedCount = 1;
   w.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(&boxPosition));
   w.engine.jump(0x29a450, reinterpret_cast<std::uintptr_t>(&slowTargetLookup));
   targetDistance = 4.9f;
   slowTargetLookups = 0;
   const auto before = g_success.load();
   for (unsigned frame = 0; frame < 4; ++frame) tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && disabledItems == 1);
   CHECK(g_success.load() == before + 1 && slowTargetLookups == 0u);
 });
 run("Craft_UnderwaterAlgae ContainerItem inside distant 49-child ComplexContainerArea collects while swimming", [] {
   World w; NativeBox box(w);
   const auto& area = kClasses[kComplexContainerAreaIndex];
   w.field(parentBox, 0, w.game.base + area.primary);
   w.field(parentBox, 0x18, w.game.base + area.control);
   w.field(parentBox, 0x28, w.game.base + area.igs);
   w.field(parentBox, 0x58, w.game.base + area.shared);
   // Match live game: 49-child ComplexContainerArea 60.9m away, Craft_UnderwaterAlgae (296) at index 1/49,
   // taken (+0x400) has non-zero upper bits (104) with bit 0 clear, and MoveController is inactive (swimming).
   const auto algae = w.descriptor(6, 0x1557e68, 5, 18, 999999, "Craft_UnderwaterAlgae");
   w.field(algae, 0x58, std::uint32_t{296});
   w.sitem(w.target + 0x330, algae, 1);
   w.field(w.target, 0x400, std::uint8_t{105}); // odd bit 0 = taken -> must skip
   std::array<std::uintptr_t, 49> nodes{};
   for (std::size_t i = 0; i < nodes.size(); ++i) nodes[i] = w.allocate(0x30) + 0x20;
   for (std::size_t i = 0; i < nodes.size(); ++i) {
     const auto child = (i == 1) ? w.target : childTwo;
     w.field(nodes[i] - 0x20, 0, child + 0x58);
     w.field(nodes[i] - 0x18, 0, child);
     w.field(nodes[i], 0, i + 1 < nodes.size() ? nodes[i + 1] : std::uintptr_t{0});
     w.field(nodes[i], 8, i > 0 ? nodes[i - 1] : std::uintptr_t{0});
   }
   w.field(parentBox, 0x4a0, nodes.front());
   w.field(parentBox, 0x4a8, nodes.back());
   w.field(parentBox, 0x4b0, std::uint32_t{49});
   auto splitPos = +[](void* object, float* position) -> float* {
     position[0] = (reinterpret_cast<std::uintptr_t>(object) == parentBox + 0x18) ? 60.9f : 2.24f;
     position[1] = position[2] = 0.0f;
     return position;
   };
   w.engine.jump(0x13c920, reinterpret_cast<std::uintptr_t>(static_cast<float*(__fastcall*)(void*, float*)>(splitPos)));
   w.field(moveCtrl, 0x10, std::uint8_t{0});
   selectedObjects = {w.target, 0, 0}; selectedCount = 1;
   const auto before = g_success.load();
   tick();
   CHECK(w.fixtureAdds == 0 && w.fixtureConsumers == 0 && g_success.load() == before);
   w.field(w.target, 0x400, std::uint8_t{104}); // even bit 0 = untaken -> must collect
   tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1 && disabledItems == 1);
   CHECK((w.field<std::uint8_t>(w.target, 0x400) & 1u) == 1u && g_success.load() == before + 1);
   tick(); tick();
   CHECK(w.fixtureAdds == 1 && w.fixtureConsumers == 1);
 });
 FreeLibrary(nativeImage);std::printf("PASS box loot: %u cases %u assertions; original CI/ItemSpawner query/gate/submit and inventory wrapper, original complex/area Open/state/visual dispatch, private effects only.\n",cases,assertions.load());
}

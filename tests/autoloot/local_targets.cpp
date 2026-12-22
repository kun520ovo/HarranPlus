#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"
using namespace scheduler_fixture;
namespace {
bool removeSource=true,partialReceipt=false,markOnly=false,destroyDuring=false;
unsigned marked=0;
std::uintptr_t delegatedBody=0;
std::uintptr_t zombieModule=0;
std::uintptr_t zombieDeath=0;
bool enumerateZombieFirst=true;
unsigned bodyInnerQueries=0, zombieBodySubmits=0;
void* __fastcall findDelegated(void* level,std::int32_t id){
  CHECK(reinterpret_cast<std::uintptr_t>(level)==world->level);
  if(id==43)return reinterpret_cast<void*>(delegatedBody+0x28);
  return fixtureFindLocal(level,id);
}
bool __fastcall enumerateHuman(void*,NativeVector* output,const float*,float,const void*,bool,const int*) {
  auto* value=static_cast<std::uintptr_t*>(std::malloc(8));CHECK(value);*value=world->target+0x18;
  output->buffer=reinterpret_cast<std::uintptr_t>(value);output->count=output->capacity=1;return true;
}
std::uint32_t __fastcall bodyQuery(void* object,const void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(object)==delegatedBody&&nativeContextGate(context,g_budget.identity));
  return action;
}
bool __fastcall bodyGate(void*,std::uint32_t requested,const void*){CHECK(requested==1);return true;}
float* __fastcall anyPosition(void*,float* output){output[0]=output[1]=output[2]=0;return output;}
void __fastcall delegatedConsumer(void* actor,void* object,const void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(object)==delegatedBody&&nativeContextGate(context,g_budget.identity));
  ++world->fixtureConsumers;hookAddCore(actor,reinterpret_cast<void*>(delegatedBody+0x388),2,false,0,nullptr);
}
std::uintptr_t __fastcall delegatedAdd(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context){
  CHECK(origin==2);return fixtureAdd(actor,payload,2,flag,group,context);
}
void* __fastcall selectPayload(void* object) {
  CHECK(reinterpret_cast<std::uintptr_t>(object)==world->target);
  const auto count=world->field<std::uint32_t>(world->target,0x678);
  return count>marked?reinterpret_cast<void*>(world->field<std::uintptr_t>(world->target,0x670)+marked*0xd8):nullptr;
}
void __fastcall fillHumanList(void* object,void*,std::uint8_t,NativeVector* output) {
  CHECK(output&&output->count==0&&output->buffer==0&&output->allocatorTag==0x1f);
  auto selected=selectPayload(object);
  if(selected){
    auto* entry=static_cast<std::uintptr_t*>(std::malloc(8));CHECK(entry);
    *entry=reinterpret_cast<std::uintptr_t>(selected);output->buffer=reinterpret_cast<std::uintptr_t>(entry);
    output->count=output->capacity=1;
  }
}
std::uintptr_t __fastcall humanAdd(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context) {
  CHECK(origin==3);world->partial=partialReceipt;
  return fixtureAdd(actor,payload,2,flag,group,context);
}
void __fastcall humanConsumer(void* actor,void* target,const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(target)==world->target&&nativeContextGate(context,g_budget.identity));
  ++world->fixtureConsumers;
  auto pointer=world->field<std::uintptr_t>(world->target,0x670)+marked*0xd8;
  hookAddCore(actor,reinterpret_cast<void*>(pointer),3,false,0,nullptr);
  if(markOnly)++marked;
  else if(removeSource){
    auto count=world->field<std::uint32_t>(world->target,0x678);
    world->field(world->target,0x678,count-1);world->field(world->target,0x670,pointer+0xd8);
  }
  if(destroyDuring){
    for(auto& e:g_history)if(e.occupied()&&e.root==world->target)pickup_identity::detach(world->game.base,e.observer);
    const auto owner=world->field<std::uintptr_t>(world->target,0x48);
    world->field(owner,0x40,std::uint64_t{1ull<<33});
  }
}
void human(World& w,unsigned count=2) {
  prepare(w);selectClass(w,3);enumerateBody=true;removeSource=true;partialReceipt=false;markOnly=false;destroyDuring=false;marked=0;
  w.field(w.target,0x688,std::int32_t{2});w.field(w.target,0x12b9,std::uint8_t{1});
  w.field(w.target,0xd50,std::uintptr_t{0});w.field(w.target,0x700,std::uintptr_t{0});w.field(w.target,0x708,std::uintptr_t{0});
  auto array=w.allocate(count*0xd8);w.field(w.target,0x670,array);w.field(w.target,0x678,count);
  for(unsigned index=0;index<count;++index)w.sitem(array+index*0xd8,w.descriptors[0],100);
  executable(w.game,0x5e41c0,pickup_identity::kHumanDead,sizeof(pickup_identity::kHumanDead));
  executable(w.game,0x5e43b0,pickup_identity::kHumanDeadAlternate,sizeof(pickup_identity::kHumanDeadAlternate));
  // Execute the exact EC2200 selector wrapper and CRT-free path. The complex
  // quest/list filter callee is a fixture that supplies its selected pointer.
  executable(w.game,0xec2200,pickup_identity::kHumanSelect,sizeof(pickup_identity::kHumanSelect));
  w.game.jump(0xec2d40,reinterpret_cast<std::uintptr_t>(&fillHumanList));
  w.game.put(0x137a3d0,reinterpret_cast<std::uintptr_t>(&std::free));
  g_consumerOverride.store(&humanConsumer);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&humanAdd));
  auto owner=w.field<std::uintptr_t>(w.target,0x48);w.field(owner,0x78,std::uintptr_t{0});
}
bool __fastcall enumerateZombie(void*,NativeVector* output,const float*,float,const void*,bool,const int*){
  auto* values=static_cast<std::uintptr_t*>(std::malloc(16));CHECK(values);
  values[0]=(enumerateZombieFirst?world->target:delegatedBody)+0x18;
  values[1]=(enumerateZombieFirst?delegatedBody:world->target)+0x18;
  output->buffer=reinterpret_cast<std::uintptr_t>(values);output->count=output->capacity=2;return true;
}
std::uint32_t __fastcall zombieInnerQuery(void* body,const void* context){
  ++bodyInnerQueries;return bodyQuery(body,context);
}
bool __fastcall zombieBodySubmit(void* body,std::uint32_t requested,const void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(body)==delegatedBody&&requested==1);
  CHECK(nativeContextGate(context,g_budget.identity));++zombieBodySubmits;
  hookAddCore(reinterpret_cast<void*>(world->player),reinterpret_cast<void*>(delegatedBody+0x388),2,false,0,nullptr);
  return true;
}
bool __fastcall noHumanPayload(void* human,std::uint32_t requested,const void* context){
  CHECK(reinterpret_cast<std::uintptr_t>(human)==world->target&&requested==1);
  CHECK(nativeContextGate(context,g_budget.identity));return true;
}
void __fastcall zombieConsumer(void*,void* target,const void* context){
  // Exercise original Human wrappers, original Zombie query/gate/submit and
  // original 2BA460 body delegation. Inventory effects remain fixture-owned.
  CHECK(reinterpret_cast<std::uintptr_t>(target)==world->target);++world->fixtureConsumers;
  CHECK(gameFunction<QueryAction>(0x18e280)(target,context)==1);
  CHECK(gameFunction<GateAction>(0x18e820)(target,1,context));
  gameFunction<SubmitAction>(0x18e7c0)(target,1,context);
}
void zombie(World& w, std::uintptr_t moduleTable=0x146d860){
  human(w,1);w.field(w.target,0x688,std::uint32_t{0});w.field(w.target,0x678,std::uint32_t{0});
  // Match the real scene: HumanAI+12B9 is false; DeathModule+9B is true.
  zombieDeath=w.allocate(0x100);w.field(zombieDeath,0x4c,0.0f);w.field(zombieDeath,0x9b,std::uint8_t{1});
  w.field(w.target,0x12b9,std::uint8_t{0});w.field(w.target,0xc18,std::uintptr_t{1});w.field(w.target,0xce0,zombieDeath);
  w.field(w.target,0x670,std::uintptr_t{0});delegatedBody=w.allocate(0x700);zombieModule=w.allocate(0x400);
  const auto& cls=kClasses[1];
  w.field(delegatedBody,0,w.game.base+cls.primary);w.field(delegatedBody,0x18,w.game.base+cls.control);
  w.field(delegatedBody,0x28,w.game.base+cls.igs);w.field(delegatedBody,0x58,w.game.base+cls.shared);
  const auto owner=w.allocate(0x100);const auto native=w.field<std::uintptr_t>(w.level,8);
  w.field(delegatedBody,0x20,owner);w.field(delegatedBody,0x48,owner);w.field(owner,0x20,delegatedBody+0x28);
  w.field(owner,0x48,native);w.field(owner,0x50,std::int32_t{43});w.field(owner,0xe8,std::uintptr_t{1});
  w.field(delegatedBody,0x338,std::int32_t{1});w.field(delegatedBody,0x4f0,std::uint32_t{0xffffffffu});
  w.field(delegatedBody,0x560,w.target+0x58);w.field(delegatedBody,0x568,w.target);
  w.field(w.target,0x1768,delegatedBody+0x58);w.field(w.target,0x1770,delegatedBody);
  w.field(w.target,0xd50,zombieModule);w.field(zombieModule,0,w.game.base+moduleTable);
  w.field(zombieModule,0x40,w.target);w.field(zombieModule,0x4c,0.0f);
  w.sitem(delegatedBody+0x388,w.descriptors[0],100);
  w.game.put(moduleTable+0x8d8,w.game.base+0x30be80);w.game.put(moduleTable+0x8e0,w.game.base+0x30bf80);
  w.game.put(moduleTable+0x8e8,w.game.base+0x30c060);
  executable(w.game,0x18e280,pickup_identity::kHumanQuery,sizeof(pickup_identity::kHumanQuery));
  executable(w.game,0x18e820,pickup_identity::kHumanGate,sizeof(pickup_identity::kHumanGate));
  executable(w.game,0x18e7c0,pickup_identity::kHumanSubmit,sizeof(pickup_identity::kHumanSubmit));
  executable(w.game,0x30be80,pickup_identity::kZombieQuery,sizeof(pickup_identity::kZombieQuery));
  executable(w.game,0x30bf80,pickup_identity::kZombieGate,sizeof(pickup_identity::kZombieGate));
  executable(w.game,0x30c060,pickup_identity::kZombieSubmit,sizeof(pickup_identity::kZombieSubmit));
  executable(w.game,0x2ba460,pickup_identity::kZombieBaseSubmit,sizeof(pickup_identity::kZombieBaseSubmit));
  executable(w.game,0xa5bd00,kBodyQuery,sizeof(kBodyQuery));
  w.game.jump(0xa5bd30,reinterpret_cast<std::uintptr_t>(&zombieInnerQuery));
  w.game.jump(cls.gate,reinterpret_cast<std::uintptr_t>(&bodyGate));
  w.game.jump(cls.submit,reinterpret_cast<std::uintptr_t>(&zombieBodySubmit));
  w.game.jump(0xec6cc0,reinterpret_cast<std::uintptr_t>(&noHumanPayload));
  w.engine.jump(0x29a450,reinterpret_cast<std::uintptr_t>(&findDelegated));
  w.engine.jump(0x299560,reinterpret_cast<std::uintptr_t>(&enumerateZombie));
  w.engine.jump(0x13c920,reinterpret_cast<std::uintptr_t>(&anyPosition));
  std::uintptr_t skills=w.field<std::uintptr_t>(w.player,0xe58),table=w.field<std::uintptr_t>(skills,0xd0);
  auto entries=w.field<std::uintptr_t>(table,0);w.field(w.field<std::uintptr_t>(entries,0x32a*8),8,0.0f);
  g_consumerOverride.store(&zombieConsumer);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&delegatedAdd));
  enumerateZombieFirst=true;bodyInnerQueries=zombieBodySubmits=0;
}
}
std::uintptr_t valuable(World& w, unsigned id, const char* name) {
  const auto desc=w.descriptor(5,0x1557e68,9,20,198,name);
  w.field(desc,0x58,id);
  const auto pool=w.game.get<std::uintptr_t>(0x1d0b2f0+0x68),data=w.allocate((id+1)*8);
  w.field(pool-0x20,0,-2);w.field(pool-0x18,0,data);w.field(pool-0x10,0,id+1);w.field(data,id*8,desc);
  w.field(w.net,0,w.game.base+0x1728ac8);w.game.put(0x1728ac8+0x68,w.game.base+0xcd5280);
  return desc;
}
std::uintptr_t __fastcall addValuable(void* actor,void* payload,std::uint32_t origin,bool flag,std::uint32_t group,void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player && origin==(selectedClass==0?11u:2u) && !flag && group==0 && !context);
  PayloadView item;CHECK(borrowedPayload(reinterpret_cast<std::uintptr_t>(payload),item));
  const auto fresh=world->allocate(0x140),row=world->allocate(8);
  world->sitem(fresh+0x40,item.descriptor.address,item.count);world->field(row,0,fresh);
  world->field(world->net,0x40,row);world->field(world->net,0x48,1u);world->field(world->net,0x4c,1u);
  ++world->fixtureAdds;return fresh;
}
int main(){
  for(auto cls:{0u,2u})for(auto item:{std::pair<unsigned,const char*>{997,"misc_cigarettes"},{998,"misc_coffee"},
      {999,"misc_cosmetics"},{1002,"misc_jewels"},{1003,"misc_pouch"}})
  run("loose and ordinary-container valuables produce one inventory receipt",[cls,item]{
    World w;prepare(w);selectClass(w,cls);enumerateBody=true;const auto desc=valuable(w,item.first,item.second);
    w.sitem(w.mainPayload,desc,2);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addValuable));const auto before=g_success.load();
    for(unsigned n=0;n<4;++n)tick(0.25f);
    CHECK(w.fixtureAdds==1 && w.fixtureConsumers==1 && g_success.load()==before+1);
    const auto stored=w.field<std::uintptr_t>(w.field<std::uintptr_t>(w.net,0x40),0);
    CHECK(w.field<int>(stored,0x40)==2);
  });
  for(auto table:{0x146d860u,0x1459878u,0x1469da8u})
  for(auto item:{std::pair<unsigned,const char*>{997,"misc_cigarettes"},{998,"misc_coffee"},{999,"misc_cosmetics"},
      {1002,"misc_jewels"},{1003,"misc_pouch"},{2425,"ZZZZ3_misc_premium_cigarettes"},
      {2426,"ZZZZ3_misc_premium_cosmetics"},{2427,"ZZZZ3_misc_premium_jewels"},{2428,"ZZZZ3_misc_premium_pouch"}})
  run("valuable corpse items use native zombie dispatch and a single complete receipt",[table,item]{
    World w;zombie(w,table);const auto desc=valuable(w,item.first,item.second);w.sitem(delegatedBody+0x388,desc,1);
    g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addValuable));const auto receipts=g_success.load();
    for(unsigned n=0;n<4;++n)tick(0.25f);
    CHECK(g_success.load()==receipts+1 && w.fixtureAdds==1 && w.fixtureConsumers==1 && zombieBodySubmits==1);
  });
  for(unsigned problem=0;problem<5;++problem)run("quest and changed valuable identities and CantTakeInventoryFull stay manual",[problem]{
    World w;zombie(w);const auto desc=valuable(w,998,"misc_coffee");w.sitem(delegatedBody+0x388,desc,1);
    g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&addValuable));
    if(problem==0)w.field(desc,0x78,std::uint32_t{(9<<8)|21});
    if(problem==1)w.named(desc+0x18,"quest_coffee_delivery");
    if(problem==2)w.field(desc,0x58,999u);
    if(problem==3)w.field(delegatedBody,0x4f0,123u);
    if(problem==4)action=23;
    tick(0.25f);CHECK(w.fixtureAdds==0 && w.fixtureConsumers==0);
  });
  SetUnhandledExceptionFilter(fixture::exceptionReport);
  for(unsigned cls=0;cls<3;++cls)run("unreplicated local target reaches complete receipt",[cls]{
    World w;prepare(w);selectClass(w,cls);enumerateBody=true;
    auto owner=w.field<std::uintptr_t>(w.target,0x48);w.field(owner,0x78,std::uintptr_t{0});
    auto successes=g_success.load();tick();tick();tick();tick();
    CHECK(g_success.load()==successes+1&&w.fixtureConsumers==1);
  });
  run("local lookup resolving another entity rejects without submitting",[]{
    World w;prepare(w);enumerateBody=true;auto owner=w.field<std::uintptr_t>(w.target,0x48);
    w.field(owner,0x20,w.target+0x30);auto submitted=g_submitted.load();tick();tick();
    CHECK(g_submitted.load()==submitted&&w.fixtureConsumers==0);
  });
  run("destroyed local target never submits",[]{
    World w;prepare(w);enumerateBody=true;auto owner=w.field<std::uintptr_t>(w.target,0x48);
    w.field(owner,0x40,std::uint64_t{1ull<<33});auto submitted=g_submitted.load();tick();tick();
    CHECK(g_submitted.load()==submitted&&w.fixtureConsumers==0);
  });
  run("human corpse own items use original consumer origin3 and advance after receipt",[]{
    World w;human(w);auto success=g_success.load();for(unsigned n=0;n<8;++n)tick();
    CHECK(g_success.load()==success+2&&w.fixtureConsumers==2&&w.fixtureAdds==2);
    CHECK(w.field<std::int32_t>(w.money,0x40)==700&&w.field<std::uint32_t>(w.target,0x678)==0);
  });
  run("alive HumanAI with loot is never automatically interacted with",[]{
    World w;human(w);w.field(w.target,0x12b9,std::uint8_t{0});auto submitted=g_submitted.load();tick();tick();
    CHECK(g_submitted.load()==submitted&&w.fixtureConsumers==0);
  });
  run("native selected item advances without compacting Human array",[]{
    World w;human(w);markOnly=true;auto success=g_success.load();for(unsigned n=0;n<8;++n)tick();
    CHECK(g_success.load()==success+2&&w.fixtureConsumers==2&&w.field<std::uint32_t>(w.target,0x678)==2);
  });
  run("unknown human action and module stay manual",[]{
    World w;human(w);auto unknown=w.allocate(0x60);w.field(w.target,0xd50,unknown);
    auto submitted=g_submitted.load();tick();tick();CHECK(g_submitted.load()==submitted&&w.fixtureConsumers==0);
  });
  run("human inventory receipt without native source removal cannot repeat",[]{
    World w;human(w,1);removeSource=false;for(unsigned n=0;n<8;++n)tick();
    CHECK(w.fixtureConsumers==1&&w.field<std::int32_t>(w.money,0x40)==600);
  });
  run("human CantTakeInventoryFull refuses before consuming first item",[]{
    World w;human(w);action=23;
    tick();tick();CHECK(w.fixtureConsumers==0&&w.field<std::uint32_t>(w.target,0x678)==2);
    action=1;for(unsigned n=0;n<6;++n)tick();
    CHECK(w.fixtureConsumers==2&&w.field<std::uint32_t>(w.target,0x678)==0);
  });
  run("consumer lifetime invalidation always clears inFlight and reclaims",[]{
    World w;human(w,1);destroyDuring=true;tick();tick();
    CHECK(w.fixtureConsumers==1);
    for(auto& e:g_history)CHECK(!e.inFlight());
    tick();tick();CHECK(g_historyCount==0&&w.fixtureConsumers==1);
  });
  run("failed identity creation preserves a collision-chain quarantine",[]{
    World w;prepare(w);g_insideTick=true;w.lease.generation=41;g_budget.identity=w.lease;
    // This case constructs a manual synchronous transaction instead of ticking.
    g_gameThread.store(GetCurrentThreadId());
    TargetIdentity good{w.target,&kClasses[1],42,1};synchronizeHistory(w.lease);
    const auto bucket=historyBucket(good);std::int32_t collision=43;
    TargetIdentity bad=good;bad.localId=collision;
    for(std::uintptr_t offset=0x200;;offset+=16){bad.root=w.target+offset;if(historyBucket(bad)==bucket)break;}
    auto& placeholder=g_history[bucket];placeholder.setFlag(rec_flag::kOccupied,true);placeholder.root=w.target+0x100;
    placeholder.localId=collision;CHECK(pickup_identity::attach(w.game.base,placeholder.observer,w.target+0x100));++g_historyCount;
    auto* protectedEntry=targetHistory(good,w.lease);CHECK(protectedEntry&&protectedEntry!=&placeholder);
    protectedEntry->state=EntityState::Quarantined;
    pickup_identity::detach(w.game.base,placeholder.observer);g_historyCursor=bucket;reclaimHistory(w.lease);
    CHECK(placeholder.tombstone()&&!placeholder.occupied());
    CHECK(!targetHistory(bad,w.lease));
    CHECK(placeholder.tombstone());
    CHECK(targetHistory(good,w.lease,false)==protectedEntry&&protectedEntry->quarantined());
    TargetIdentity changedLoot=good;changedLoot.lootId=999;
    CHECK(targetHistory(changedLoot,w.lease,false)==protectedEntry&&protectedEntry->quarantined());
    const auto owner=w.field<std::uintptr_t>(w.target,0x48);w.field(owner,0x50,std::int32_t{43});
    TargetIdentity reassigned=good;reassigned.localId=43;
    CHECK(!targetHistory(reassigned,w.lease)&&protectedEntry->quarantined());
  });
  for(bool allowed:{true,false})run("verified Human delegate respects Body native action",[allowed]{
    World w;human(w);delegatedBody=w.allocate(0x700);const auto& cls=kClasses[1];
    w.field(delegatedBody,0,w.game.base+cls.primary);w.field(delegatedBody,0x18,w.game.base+cls.control);
    w.field(delegatedBody,0x28,w.game.base+cls.igs);w.field(delegatedBody,0x58,w.game.base+cls.shared);
    const auto owner=w.allocate(0x100);const auto native=w.field<std::uintptr_t>(w.level,8);
    w.field(delegatedBody,0x20,owner);w.field(delegatedBody,0x48,owner);w.field(owner,0x20,delegatedBody+0x28);
    w.field(owner,0x48,native);w.field(owner,0x50,std::int32_t{43});w.field(owner,0xe8,std::uintptr_t{1});
    w.field(delegatedBody,0x338,std::int32_t{1});w.field(delegatedBody,0x4f0,std::uint32_t{0xffffffffu});
    w.sitem(delegatedBody+0x388,w.descriptors[0],100);
    w.field(w.target,0x700,delegatedBody+0x58);w.field(w.target,0x708,delegatedBody);
    std::uintptr_t ownerSkills=0,table=0,entries=0,node=0;
    CHECK(readField(w.player,0xe58,ownerSkills)&&readField(ownerSkills,0xd0,table)&&readField(table,0,entries)&&readField(entries,0x32a*8,node));
    w.field(node,8,0.0f); // Original no-bonus branch for this body.
    w.engine.jump(0x29a450,reinterpret_cast<std::uintptr_t>(&findDelegated));
    w.engine.jump(0x299560,reinterpret_cast<std::uintptr_t>(&enumerateHuman));
    w.engine.jump(0x13c920,reinterpret_cast<std::uintptr_t>(&anyPosition));
    w.game.jump(cls.query,reinterpret_cast<std::uintptr_t>(&bodyQuery));w.game.jump(cls.gate,reinterpret_cast<std::uintptr_t>(&bodyGate));
    g_consumerOverride.store(&delegatedConsumer);g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(&delegatedAdd));
    action=allowed?1:0;auto success=g_success.load();tick();tick();tick();tick();
    CHECK(g_success.load()==success+(allowed?1:0)&&w.fixtureConsumers==(allowed?1u:0u));
    CHECK(w.field<std::int32_t>(w.money,0x40)==(allowed?600:500));
  });
  for(auto moduleTable:{0x146d860u,0x1459878u,0x1469da8u,0x145ed18u,0x1464968u,
                        0x1443f78u,0x1461188u,0x1448430u,0x144a7d0u,0x1456500u})
  for(bool humanFirst:{true,false})run("native zombie/mutant dispatch reaches attached body once from either enumeration order",[humanFirst,moduleTable]{
    World w;zombie(w,moduleTable);enumerateZombieFirst=humanFirst;
    CHECK(gameFunction<QueryAction>(0xa5bd00)(reinterpret_cast<void*>(delegatedBody),w.context.data())==0);
    auto success=g_success.load();for(unsigned n=0;n<8;++n)tick();
    CHECK(g_success.load()==success+1&&w.fixtureConsumers==1&&zombieBodySubmits==1&&bodyInnerQueries>=2);
    CHECK(w.field<std::int32_t>(w.money,0x40)==600);
    // Original actor destruction clears the observers; the surviving body
    // retains the same object history and must not award its payload again.
    w.field(w.target,0x1768,std::uintptr_t{0});w.field(w.target,0x1770,std::uintptr_t{0});
    w.field(delegatedBody,0x560,std::uintptr_t{0});w.field(delegatedBody,0x568,std::uintptr_t{0});
    for(unsigned n=0;n<4;++n)tick();
    CHECK(w.fixtureConsumers==1&&w.field<std::int32_t>(w.money,0x40)==600);
  });
  // HumanLogicModule (Rais's Men / human enemies): verify BOTH attached BodyContainer
  // (+1768/+1770) and dead-human inline/delegate loot paths, plus alive/tampered rejection.
  run("HumanLogicModule (0x1457c38) dead bandit inline items loot cleanly and reject alive NPCs",[]{
    World w;human(w);
    const auto mod=w.allocate(0x100);
    w.field(w.target,0xd50,mod);w.field(mod,0,w.game.base+0x1457c38);
    w.field(mod,0x40,w.target);w.field(mod,0x4c,0.0f);
    w.game.put(0x1457c38+0x8d8,w.game.base+0x2b9820);
    w.game.put(0x1457c38+0x8e0,w.game.base+0x2ba020);
    w.game.put(0x1457c38+0x8e8,w.game.base+0x2ba460);
    executable(w.game,0x2b9820,pickup_identity::kHumanLogicQuery,sizeof(pickup_identity::kHumanLogicQuery));
    executable(w.game,0x2ba020,pickup_identity::kHumanLogicGate,sizeof(pickup_identity::kHumanLogicGate));
    executable(w.game,0x2ba460,pickup_identity::kZombieBaseSubmit,sizeof(pickup_identity::kZombieBaseSubmit));
    // Verify isSupportedHumanLogicModule and ordinaryDeadHuman accept dead bandit, reject alive/wrong-owner/cooldown/unknown table.
    CHECK(isSupportedHumanLogicModule(w.game.base,w.game.base+0x1457c38));
    CHECK(!isSupportedHumanLogicModule(w.game.base,w.game.base+0x145bce8));
    CHECK(ordinaryDeadHuman(w.game.base,w.target));
    w.field(w.target,0x12b9,std::uint8_t{0});CHECK(!ordinaryDeadHuman(w.game.base,w.target));
    w.field(w.target,0x12b9,std::uint8_t{1});
    w.field(mod,0x40,w.player);CHECK(!ordinaryDeadHuman(w.game.base,w.target));
    w.field(mod,0x40,w.target);
    w.field(mod,0x4c,1.0f);CHECK(!ordinaryDeadHuman(w.game.base,w.target));
    w.field(mod,0x4c,0.0f);
    // Unknown module vtable must reject.
    w.field(mod,0,w.game.base+0x1450000);
    CHECK(!ordinaryDeadHuman(w.game.base,w.target));
    w.field(mod,0,w.game.base+0x1457c38);
    CHECK(ordinaryDeadHuman(w.game.base,w.target));
    // Also verify zombieBodyLink accepts HumanLogicModule attached BodyContainer.
    World wb;zombie(wb,0x1457c38);
    wb.game.put(0x1457c38+0x8d8,wb.game.base+0x2b9820);
    wb.game.put(0x1457c38+0x8e0,wb.game.base+0x2ba020);
    wb.game.put(0x1457c38+0x8e8,wb.game.base+0x2ba460);
    executable(wb.game,0x2b9820,pickup_identity::kHumanLogicQuery,sizeof(pickup_identity::kHumanLogicQuery));
    executable(wb.game,0x2ba020,pickup_identity::kHumanLogicGate,sizeof(pickup_identity::kHumanLogicGate));
    CHECK(supportedZombieLootModule(wb.game.base,zombieModule));
    CHECK(zombieBodyLink(wb.game.base,wb.target,delegatedBody));
    wb.field(zombieDeath,0x9b,std::uint8_t{0});CHECK(!zombieBodyLink(wb.game.base,wb.target,delegatedBody));
  });
  for(auto moduleTable:{0x1459878u,0x1469da8u,0x145ed18u,0x1464968u,0x1443f78u,
                        0x1461188u,0x1448430u,0x144a7d0u,0x1456500u})
  for(unsigned fault=0;fault<4;++fault)run("derived zombie requires verified owner, cooldown, death predicate, and known module table",[moduleTable,fault]{
    World w;zombie(w,moduleTable);
    if(fault==0)w.field(zombieModule,0x40,w.player);
    if(fault==1)w.field(zombieDeath,0x9b,std::uint8_t{0});
    if(fault==2)w.field(zombieModule,0x4c,1.0f);
    if(fault==3){
      constexpr auto unknown=0x145bce8u;
      for(unsigned n=0;n<3;++n)w.game.put(unknown+0x8d8+n*8,w.game.get<std::uintptr_t>(moduleTable+0x8d8+n*8));
      w.field(zombieModule,0,w.game.base+unknown);
    }
    tick(0.25f);CHECK(w.fixtureConsumers==0&&zombieBodySubmits==0&&w.fixtureAdds==0);
  });
  for(unsigned invalid=0;invalid<9;++invalid)run("zombie linkage and ordinary-state rejection precede submission (dual-source corpse supported)",[invalid]{
    World w;zombie(w);
    switch(invalid){
      case 0:w.field(w.target,0x1768,std::uintptr_t{0});break;
      case 1:w.field(delegatedBody,0x568,w.target+0x10);break;
      case 2:w.field(zombieModule,0x40,w.player);break;
      case 3:w.field(zombieModule,0x4c,1.0f);break;
      case 4:w.field(zombieModule,0,w.game.base+0x145bce8);break;
      case 5:w.field(zombieDeath,0x9b,std::uint8_t{0});break;
      case 6:w.field(w.target,0x678,std::uint32_t{1});break; // Dual-source corpse: BodyContainer loot must NOT be locked out!
      case 7:w.field(delegatedBody,0x338,std::uint32_t{2});break;
      case 8:w.field(w.target,0x1c8,std::uintptr_t{1});w.field(w.target,0x1d0,w.player+0x80);break;
    }
    auto submitted=g_submitted.load();tick();tick();
    if(invalid==6){CHECK(g_submitted.load()==submitted+1&&w.fixtureConsumers==1&&zombieBodySubmits==1);}
    else{CHECK(g_submitted.load()==submitted&&w.fixtureConsumers==0&&zombieBodySubmits==0);}
  });
  run("zombie CantTakeInventoryFull refuses before native consumer",[]{
    World w;zombie(w);action=23;
    tick();tick();CHECK(w.fixtureConsumers==0&&zombieBodySubmits==0);
  });
  run("native zombie non-Take result remains manual",[]{
    World w;zombie(w);action=0x17;auto skips=g_actionSkips.load();
    tick();tick();CHECK(w.fixtureConsumers==0&&zombieBodySubmits==0&&g_actionSkips.load()>skips);
  });
  std::printf("PASS local pickup and human corpse cases=%u assertions=%u real_game_calls=0\n",cases,assertions.load());return 0;
}

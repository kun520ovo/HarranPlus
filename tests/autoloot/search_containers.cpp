// Reproduce the live Cont_Trash container using the production tick, original
// Container Gate and Submit bytes, and a private world with observable effects.
#define DSH_SCHEDULER_NO_MAIN
#include "scheduler.cpp"
#include "../../src/runtime/version_guard.hpp"

namespace {
using namespace scheduler_fixture;
HMODULE image;
bool allowGate, delayed, replaceDuringGate;
unsigned queries, gates, states, sounds, callbacks, notifications;
unsigned rolls;
bool rollItem;
std::uintptr_t lootLevel;

std::uint32_t __fastcall querySearch(void* object,const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(object)==world->target && nativeContextGate(context,g_budget.identity));
  ++queries; return action;
}
bool __fastcall baseGate(void* object, unsigned requested, const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(object)==world->target && requested==1 && nativeContextGate(context,g_budget.identity));
  ++gates;
  if(replaceDuringGate)world->field(world->target,0x4f0,std::uint32_t{17});
  return allowGate;
}
bool __fastcall validIgs(void*) { return true; }
void* __fastcall castActor(void* actor,int,void*,void*,int) { return actor; }
void __fastcall stateChange(void* object,int next,bool) {
  CHECK(reinterpret_cast<std::uintptr_t>(object)==world->target && next==5);++states;
  if(!delayed)world->field(world->target,0x338,next);
}
void __fastcall callback(void* object) { CHECK(reinterpret_cast<std::uintptr_t>(object)==world->target);++callbacks; }
void __fastcall sound(void*,void*,void*,float,int,float,float) { ++sounds; }
void* __fastcall allocateEvent(std::size_t size) { CHECK(size==0x30);return reinterpret_cast<void*>(world->allocate(size)); }
void* __fastcall enumNoneName(void* out, int value) {
  CHECK(value == 0);
  auto* text = static_cast<char*>(std::malloc(5));
  CHECK(text);
  std::memcpy(text, "NONE", 5);
  auto* dst = reinterpret_cast<std::uintptr_t*>(out);
  dst[0] = reinterpret_cast<std::uintptr_t>(text);
  auto* sizes = reinterpret_cast<std::uint32_t*>(dst + 1);
  sizes[0] = 4; sizes[1] = 4;
  return out;
}
void* __fastcall manager() { return reinterpret_cast<void*>(world->manager); }
void __fastcall queue(void* mgr,void* value) {
  const auto addr=reinterpret_cast<std::uintptr_t>(value);
  CHECK(reinterpret_cast<std::uintptr_t>(mgr)==world->manager && world->field<int>(addr,8)==7);
  auto& observer=*reinterpret_cast<pickup_identity::Observer*>(addr+0x10);
  CHECK(pickup_identity::attached(observer,world->target));
  pickup_identity::detach(world->game.base,observer);++notifications;
}
void __fastcall consume(void* actor,void* object,const void* context) {
  CHECK(reinterpret_cast<std::uintptr_t>(actor)==world->player && reinterpret_cast<std::uintptr_t>(object)==world->target);
  CHECK(nativeContextGate(context,g_budget.identity) && g_transaction==nullptr);
  ++world->fixtureConsumers;
  CHECK(gameFunction<SubmitAction>(kClasses[2].submit)(object,1,context));
}
// Run the stock mode-1 initializer and loot-selection wrapper. Only the
// external pool and its dependencies are supplied by the private world.
void __fastcall configured(void*) {}
int __fastcall initialState(void*) { return 1; }
bool __fastcall priorSearch(void*,void*,void*,void*) { return false; }
void* __fastcall levelForLoot(void*) { return reinterpret_cast<void*>(lootLevel); }
void* __fastcall descriptorId(void*) { return reinterpret_cast<void*>(world->descriptors[0]+0x58); }
void* __fastcall lootName(void*) { return reinterpret_cast<void*>(world->descriptors[0]+0x18); }
void __fastcall assignName(void* dest,void* source) { std::memcpy(dest,source,16); }
std::uintptr_t __fastcall chooseLoot(void* mgr,const void* key,float,void* output,std::uintptr_t,const void*,bool,bool) {
  CHECK(reinterpret_cast<std::uintptr_t>(mgr)==world->manager && reinterpret_cast<std::uintptr_t>(key)==world->target+0x510);
  CHECK(reinterpret_cast<std::uintptr_t>(output)==world->mainPayload && world->field<int>(world->target,0x338)==0);
  ++rolls;
  if(rollItem)world->sitem(world->mainPayload,world->descriptors[0],100);
  return rollItem ? 1 : 0;
}
void __fastcall routeConsumer(void* actor,void* object,const void* context) {
  if(g_transaction) scheduler_fixture::consumer(actor,object,context);
  else consume(actor,object,context);
}

void name(World& w,std::uintptr_t offset,const char* text) {
  const auto length=static_cast<std::uint32_t>(std::strlen(text));
  w.field(w.target,offset,length?w.string(text):std::uintptr_t{0});w.field(w.target,offset+8,length);w.field(w.target,offset+12,length);
}
void setup(World& w) {
  prepare(w);selectClass(w,2);enumerateBody=true;allowGate=true;delayed=replaceDuringGate=false;
  queries=gates=states=sounds=callbacks=notifications=0;
  w.field(w.target,0x50,std::uint8_t{1});w.field(w.target,0x338,1);w.field(w.target,0x388,1);
  w.field(w.target,0x380,1);w.field(w.target,0x494,1);
  w.field(w.target,0x3a8,std::uintptr_t{0});w.field(w.target,0x498,std::uint8_t{0x18});
  w.field(w.target,0x4d8,std::uint32_t{0});w.field(w.target,0x510,std::uint32_t{1});
  name(w,0x4a0,"trash_search");name(w,0x4b0,"loot");name(w,0x518,"Cont_Trash");
  w.field(w.player,0x50,std::uint8_t{1});w.field(w.player,0x9a8,std::uint32_t{0});
  for(auto range : {std::pair<unsigned,unsigned>{0xa78370,381},{0xa784f0,1259},{0x799910,0x93},
                     {0xa766c0,0x171},{0xa76d80,0x497}})
    executable(w.game,range.first,reinterpret_cast<const std::uint8_t*>(image)+range.first,range.second);
  w.game.jump(kClasses[2].query,reinterpret_cast<std::uintptr_t>(&querySearch));
  w.game.jump(0xef71b0,reinterpret_cast<std::uintptr_t>(&baseGate));w.game.jump(0x134ec60,reinterpret_cast<std::uintptr_t>(&castActor));
  w.game.put(0x137ec48,reinterpret_cast<std::uintptr_t>(&validIgs));w.game.put(0x137ac20,reinterpret_cast<std::uintptr_t>(&sound));
  w.game.put(0x137a3d0,reinterpret_cast<std::uintptr_t>(&std::free));
  w.game.put(0x137a3d8,reinterpret_cast<std::uintptr_t>(&allocateEvent));w.game.jump(0x30ea70,reinterpret_cast<std::uintptr_t>(&manager));
  w.game.jump(0x791750,reinterpret_cast<std::uintptr_t>(&enumNoneName));
  w.game.jump(0x2fbaf0,reinterpret_cast<std::uintptr_t>(&queue));
  w.game.put(kClasses[2].primary+0x610,w.game.base+0xa78e00);w.game.jump(0xa78e00,reinterpret_cast<std::uintptr_t>(&stateChange));
  w.game.put(kClasses[2].primary+0x638,w.game.base+0xa7a830);w.game.jump(0xa7a830,reinterpret_cast<std::uintptr_t>(&callback));
  g_consumerOverride.store(&consume);
}
void initializeNative(World& w,bool hasItem) {
  rollItem=hasItem;rolls=0;
  w.field(w.target,0x338,0);w.field(w.target,0x494,0);w.field(w.target,0x384,std::uint8_t{0});
  w.game.put(kClasses[2].control+0x1b8,reinterpret_cast<std::uintptr_t>(&validIgs));
  const auto table=w.allocate(0x60);w.field(w.target,0x1a0,table);w.field(table,0x48,reinterpret_cast<std::uintptr_t>(&configured));
  w.game.put(kClasses[2].primary+0x618,reinterpret_cast<std::uintptr_t>(&initialState));
  w.game.jump(0xa773c0,reinterpret_cast<std::uintptr_t>(&configured));
  w.game.put(0x137ead0,reinterpret_cast<std::uintptr_t>(&fixturePosition));
  w.game.jump(0x785a30,reinterpret_cast<std::uintptr_t>(&priorSearch));
  lootLevel=w.allocate(0xb00);w.field(lootLevel,0xa48,w.manager);
  w.game.put(0x137b220,reinterpret_cast<std::uintptr_t>(&levelForLoot));
  w.game.jump(0x788270,reinterpret_cast<std::uintptr_t>(&chooseLoot));
  w.game.put(0x1563750+0xb58,reinterpret_cast<std::uintptr_t>(&descriptorId));
  w.game.put(0x1563750+0x1b0,reinterpret_cast<std::uintptr_t>(&descriptorId));
  w.game.jump(0x6f2780,reinterpret_cast<std::uintptr_t>(&lootName));w.game.jump(0xaad30,reinterpret_cast<std::uintptr_t>(&assignName));
  tick(0.25f);CHECK(!rolls && !states && !w.fixtureConsumers);
  using Init=void(__fastcall*)(void*);
  gameFunction<Init>(0xa766c0)(reinterpret_cast<void*>(w.target+0x28));
  CHECK(rolls==1 && w.field<int>(w.target,0x338)==1 && w.field<int>(w.target,0x494)==1);
  CHECK((w.field<unsigned>(w.target,0x4d8)!=0)==hasItem && ((w.field<std::uint8_t>(w.target,0x498)&2)!=0)==hasItem);
  g_consumerOverride.store(&routeConsumer);
}
}

int wmain(int argc,wchar_t** argv) {
  CHECK(argc==2);SetUnhandledExceptionFilter(fixture::exceptionReport);
  image=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  CHECK(image && dying_light::runtime::validateGameIdentity(image));
  for(bool hasItem:{true,false})run("native initializer rolls before the ready state; pickup never rolls again",[hasItem]{
    World w;setup(w);initializeNative(w,hasItem);const auto success=g_success.load();
    if(hasItem){action=23;tick(0.25f);
      CHECK(!states && w.field<int>(w.target,0x338)==1 && !w.fixtureConsumers);action=1;}
    for(unsigned n=0;n<8;++n)tick(0.25f);
    CHECK(rolls==1 && w.fixtureConsumers==1 && states==unsigned(!hasItem) && notifications==unsigned(!hasItem));
    CHECK(w.fixtureAdds==unsigned(hasItem) && g_success.load()==success+unsigned(hasItem));
    CHECK(w.field<int>(w.money,0x40)==(hasItem?600:500));
  });
  for(bool defer:{false,true})run("observed trash search dispatches once without claiming an inventory receipt",[defer]{
    World w;setup(w);delayed=defer;targetDistance=1.91f;
    const auto success=g_success.load(),submitted=g_submitted.load();
    const auto money=w.field<int>(w.money,0x40);
    for(unsigned n=0;n<10;++n)tick(0.25f);
    CHECK(w.fixtureConsumers==1 && states==1 && callbacks==1 && sounds==1 && notifications==1);
    CHECK(w.field<int>(w.target,0x338)==(defer?1:5));
    CHECK(w.fixtureAdds==0 && w.field<int>(w.money,0x40)==money && g_success.load()==success && g_submitted.load()==submitted);
  });
  struct SearchPreset { std::uint32_t pool; const char* lootType; const char* openSound; std::uint32_t initState; };
  for (const auto preset : {
      SearchPreset{26u, "Bag", "open_trash", 1u},
      SearchPreset{0u, "ATM", "open_trash", 1u},
      SearchPreset{0u, "office_trash", "trash_search", 1u},
      SearchPreset{29u, "CashDesk", "open_cashdesk", 1u},
      SearchPreset{0u, "ATM", "", 1u},
      SearchPreset{0u, "HotDogCart", "open_trash", 1u},
      SearchPreset{0u, "PartsComponents_Sedan", "", 1u},
      SearchPreset{26u, "Bag", "open_trash", 2u},
      SearchPreset{0u, "HRChest_Coins", "open_wooden_chest", 1u},
      SearchPreset{0u, "HRWeaponChest_Default", "open_wooden_chest", 1u},
      SearchPreset{0u, "HRWeaponChest_Old", "open_wooden_chest", 1u},
      SearchPreset{0u, "HealingPotions", "open_wooden_chest", 1u},
      SearchPreset{0u, "CoinPurse_Small", "pick_up_money", 1u},
      SearchPreset{0u, "CoinPurse_Medium", "pick_up_money", 1u},
      SearchPreset{0u, "Wardrobe", "open_wooden_wardrobe", 1u},
      SearchPreset{34u, "", "open_fridge", 1u},
      SearchPreset{32u, "", "open_wicker_basket", 1u},
      SearchPreset{25u, "", "open_wooden_chest", 1u},
  }) run("all ordinary Trigger_Search and Hellraid chest/purse containers complete empty search once", [preset] {
    World w; setup(w);
    w.field(w.target, 0x510, preset.pool);
    w.field(w.target, 0x494, preset.initState);
    name(w, 0x518, preset.lootType);
    name(w, 0x4a0, preset.openSound);
    const auto success = g_success.load(), submitted = g_submitted.load();
    for (unsigned n = 0; n < 6; ++n) tick(0.25f);
    CHECK(w.fixtureConsumers == 1 && states == 1 && callbacks == 1 && sounds == 1 && notifications == 1);
    CHECK(w.field<int>(w.target, 0x338) == 5);
    CHECK(w.fixtureAdds == 0 && g_success.load() == success && g_submitted.load() == submitted);
  });
  for(unsigned fault=0;fault<23;++fault)run("foreign, locked, special, concrete or changed loot cannot take the search-only path",[fault]{
    World w;setup(w);
    switch(fault){
      case 0:name(w,0x518,"Challenge_FamilyDoctor");break;
      case 1:name(w,0x4a0,"story_search");break;
      case 2:w.field(w.target,0x240,1);break;
      case 3:w.field(w.target,0x338,10);break;
      case 4:w.field(w.target,0x4f0,std::uint32_t{12});break;
      case 5:w.field(w.target,0x528,w.player);break;
      case 6:w.field(w.target,0x4d8,std::uint32_t{3});break;
      case 7:w.field(w.target,0x498,std::uint8_t{2});break;
      case 8:w.field(w.target,0x3a8,w.allocate(0x200));break;
      case 9:w.field(w.target,0x450,w.player+0x158);w.field(w.target,0x458,w.player+0x100);break;
      case 10:targetDistance=10.001f;break;
      case 11:w.field(w.target,0x1c8,w.player+0x158);w.field(w.target,0x1d0,w.player+0x100);break;
      case 12:action=24;break;
      case 13:allowGate=false;break;
      case 14:replaceDuringGate=true;break;
      case 15:w.field(w.target,0x380,2);break;
      case 16:w.field(w.target,0x494,0);break;
      case 17:w.field(w.target,0x4e8,1);break;
      case 18:w.field(w.target,0x510,0);break;
      case 19:w.field(w.target,0x50,std::uint8_t{0});break;
      case 20:w.field(w.target,0x510,0);name(w,0x518,"NONE");break;
      case 21:w.field(w.target,0x510,0);name(w,0x518,"");break;
      case 22:w.field(w.target,0x510,0);name(w,0x518,"Quest_WaterFacility_Goon");break;
    }
    tick(0.25f); CHECK(!w.fixtureConsumers && !w.fixtureAdds && !states && !notifications);
    if(fault==12)CHECK(queries==1 && gates==0);
    if(fault==13 || fault==14)CHECK(queries==1 && gates==1);
  });
  run("temporary native rejection retries on a fresh context",[]{
    World w;setup(w);allowGate=false;tick(0.25f);CHECK(!states);
    allowGate=true;tick(0.25f);CHECK(states==1 && notifications==1 && !w.fixtureAdds);
  });
  run("ordinary container with non-hardcoded open sound searches cleanly without brittle sound whitelist",[]{
    World w;setup(w);name(w,0x4a0,"open_metal_crate");
    tick(0.25f);CHECK(states==1 && notifications==1 && !w.fixtureAdds);
  });
  run("native state 5 closes a delayed search and a genuine refill can be searched again",[]{
    World w;setup(w);delayed=true;
#ifndef DSH_PICKUP_SOURCE
    const auto before=pickupHookDiagnostics();
#endif
    tick(0.25f);tick(0.25f);CHECK(states==1 && w.fixtureConsumers==1);
    w.field(w.target,0x338,5);tick(0.25f);tick(0.25f);CHECK(states==1);
    w.field(w.target,0x338,1);delayed=false;tick(0.25f);tick(0.25f);
    CHECK(w.fixtureConsumers==2 && states==2 && w.fixtureAdds==0);
#ifndef DSH_PICKUP_SOURCE
    const auto after=pickupHookDiagnostics();
    CHECK(after.searchRequests==before.searchRequests+2 && after.searchCompletions==before.searchCompletions+2);
    CHECK(after.successfulReceipts==before.successfulReceipts && after.submitted==before.submitted);
#endif
  });
  run("later concrete payload still respects native take gate and collects once",[]{
    World w;setup(w);delayed=true;const auto success=g_success.load();tick(0.25f);CHECK(states==1);
    w.sitem(w.mainPayload,w.descriptors[0],100);g_consumerOverride.store(&scheduler_fixture::consumer);
    action=23;tick(0.25f);CHECK(w.fixtureAdds==0);
    action=1;for(int n=0;n<4;++n)tick(0.25f);
    CHECK(g_success.load()==success+1 && w.fixtureAdds==1 && w.field<int>(w.money,0x40)==600 && states==1);
  });
  run("hellraid coin chests, purses, and corpses credit InventoryHellraidMoney cleanly once", [] {
    static std::uintptr_t hrWallet = 0;
    auto hrAdd = +[](void* actor, void* payload, std::uint32_t origin, bool inherited, std::uint32_t group, void*) -> std::uintptr_t {
      CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && origin == 2 && !inherited && group == 0);
      auto a = reinterpret_cast<std::uintptr_t>(payload);
      std::uintptr_t desc = 0; std::int32_t count = 0; std::uint32_t packed = 0;
      CHECK(readField(a, 0x20, desc) && readField(a, 0, count) && readField(desc, 0x78, packed));
      CHECK((packed & 255u) == 5 && ((packed >> 8) & 0xfffu) == 141);
      ++world->fixtureAdds;
      const auto bal = world->field<std::int32_t>(hrWallet, 0x40);
      world->field(hrWallet, 0x40, bal + count);
      return 0;
    };
    auto hrBodyConsumer = +[](void* actor, void* object, const void* context) {
      CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && reinterpret_cast<std::uintptr_t>(object) == world->target);
      CHECK(nativeContextGate(context, g_budget.identity));
      ++world->fixtureConsumers;
      hookAddCore(actor, reinterpret_cast<void*>(world->mainPayload), 2, false, 0, nullptr);
    };
    for (std::size_t clsIdx : {std::size_t{2}, std::size_t{1}}) {
      World w; prepare(w); selectClass(w, clsIdx); enumerateBody = true;
      const auto coin = w.descriptor(5, 0x1557e68, 141, 5, 10000, "Cash_Hellraid_Coin");
      const auto pool = w.game.get<std::uintptr_t>(0x1d0b2f0 + 0x68);
      w.field(w.field<std::uintptr_t>(pool - 0x18, 0), 5 * 8, coin);
      w.field(pool - 0x10, 0, 6u);
      hrWallet = w.allocate(0x80);
      w.field(hrWallet, 0, w.game.base + 0x1728c40);
      w.field(hrWallet, 0x40, std::int32_t{100});
      w.field(hrWallet, 0x58, std::int32_t{5});
      w.field(w.aggregate, GameLayout::inventoryWalletsOffset + 9 * 8, hrWallet);
      w.sitem(w.mainPayload, coin, 250);
      g_consumerOverride.store(hrBodyConsumer);
      g_original[kAddCoreHookIndex].store(reinterpret_cast<void*>(hrAdd));
      const auto success = g_success.load();
      action = 23;
      tick(0.25f); CHECK(w.fixtureConsumers == 0 && w.fixtureAdds == 0);
      action = 1;
      for (unsigned n = 0; n < 4; ++n) tick(0.25f);
      CHECK(w.fixtureConsumers == 1 && w.fixtureAdds == 1);
      CHECK(w.field<std::int32_t>(hrWallet, 0x40) == 350 && w.field<std::int32_t>(w.money, 0x40) == 500);
      CHECK(g_success.load() == success + 1);
    }
  });
  run("empty BodyContainer auto-searches once and rejects non-empty or non-take corpses", [] {
    static bool changeState = true;
    auto emptyBodyConsumer = +[](void* actor, void* object, const void* context) {
      CHECK(reinterpret_cast<std::uintptr_t>(actor) == world->player && reinterpret_cast<std::uintptr_t>(object) == world->target);
      CHECK(nativeContextGate(context, g_budget.identity) && g_transaction == nullptr);
      ++world->fixtureConsumers;
      if (changeState) world->field(world->target, 0x338, std::int32_t{5});
    };
    auto setupEmptyBody = [&](World& w) {
      prepare(w); selectClass(w, 1); enumerateBody = true; changeState = true;
      w.field(w.target, 0x50, std::uint8_t{1});
      w.field(w.target, 0x338, std::int32_t{1});
      w.field(w.target, 0x3a8, std::uintptr_t{0});
      w.field(w.target, 0x498, std::uint8_t{0});
      w.field(w.target, 0x4d8, std::uint32_t{0});
      w.field(w.target, 0x590, std::uint8_t{1});
      w.game.put(kClasses[1].primary + 0x610, w.game.base + 0xa78e00);
      w.game.copy(0xa5a485, reinterpret_cast<const std::uint8_t*>(image) + 0xa5a485, 24);
      w.game.copy(0xa5a4cc, reinterpret_cast<const std::uint8_t*>(image) + 0xa5a4cc, 21);
      w.game.copy(0xa5bf00, reinterpret_cast<const std::uint8_t*>(image) + 0xa5bf00, 16);
      g_consumerOverride.store(emptyBodyConsumer);
    };
    {
      World w; setupEmptyBody(w);
      const auto reqs = g_searchRequests.load(), done = g_searchCompletions.load();
      for (unsigned n = 0; n < 4; ++n) tick(0.25f);
      CHECK(w.fixtureConsumers == 1 && w.field<std::int32_t>(w.target, 0x338) == 5);
      CHECK(g_searchRequests.load() == reqs + 1 && g_searchCompletions.load() == done + 1);
    }
    for (unsigned fault = 0; fault < 5; ++fault) {
      World w; setupEmptyBody(w);
      if (fault == 0) w.field(w.target, 0x590, std::uint8_t{0});
      if (fault == 1) action = 0x36;  // camouflage / harvest
      if (fault == 2) w.field(w.target, 0x4d8, std::uint32_t{3});
      if (fault == 3) w.field(w.target, 0x4f0, std::uint32_t{7});
      if (fault == 4) targetDistance = 10.001f;
      tick(0.25f);
      CHECK(w.fixtureConsumers == 0 && w.field<std::int32_t>(w.target, 0x338) == 1);
    }
  });
  CHECK(FreeLibrary(image));std::printf("PASS searched containers: %u cases, %u assertions; native Gate and Submit in private world\n",cases,assertions.load());
}

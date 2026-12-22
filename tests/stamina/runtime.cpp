#include "fixture.hpp"
#include "source_bridge.hpp"
#include <algorithm>
#include <cstdlib>
#include <sstream>
using namespace stamina_test;
static unsigned checks=0;
static void check(bool result,const char* name){if(!result)std::fprintf(stderr,"stamina assertion %u failed: %s\n",checks+1,name);assert(result);++checks;}
static bool sameFloat(float a,float b){return floatBits(a)==floatBits(b);}
static std::vector<std::uint8_t> hexBytes(const std::string& s){assert(s.size()%2==0);std::vector<std::uint8_t> result;for(std::size_t i=0;i<s.size();i+=2){const auto x=s.substr(i,2);char* end=nullptr;const auto n=std::strtoul(x.c_str(),&end,16);assert(end&&*end==0&&n<=255);result.push_back(static_cast<std::uint8_t>(n));}return result;}
static void actualEntryChecks(){
  Fixture f;prepareEntrySources(f);
  for(bool global:{false,true}) {
    f.reset();if(global)f.globalOnly();
    check(actualCostSource(f,false)==0.0f,"selected global/local actual cost CALL");
    actualDebitSource(f,7.0f);check(mock.lastAmount==0.0f,"selected global/local actual debit CALL");
    check(actualMaximumSource(f,0)==0.0f,"selected global/local actual maximum CALL");
    check(actualCostSource(f,false,0,0,reinterpret_cast<void*>(f.foreignController))==mock.cost,"shared selected table cannot admit foreign source");
    put32(f.world,0x90,1);check(actualCostSource(f,false)==mock.cost,"selected global/local Day original cost");
    f.reset();if(global)f.globalOnly();
    mock.costMutation=[&]{put8(f.player,0x50,global?0:1);};
    check(actualCostSource(f,false)==mock.cost,"selector changed during original cost invalidates origin");
  }
  for(const auto phase:{4u,5u,6u,7u}) {
    f.reset();f.globalOnly();put32(f.world,0x90,phase);
    check(actualCostSource(f,false)==0.0f,"live global-only state covers night_start/attack/night/final");
    actualDebitSource(f,7.0f);check(mock.lastAmount==0.0f,"all native night phases suppress only verified melee debit");
    check(actualMaximumSource(f,0)==0.0f,"all native night phases admit verified melee availability");
  }
  // Raw phase identity must still survive the native getter. Expanding the
  // Night group cannot reuse an in-flight receipt across 5->6 or 7->morning.
  for(const auto nextPhase:{6u,0u,8u}) {
    f.reset();f.globalOnly();put32(f.world,0x90,nextPhase==6?5u:7u);
    mock.costMutation=[&]{put32(f.world,0x90,nextPhase);};
    check(actualCostSource(f,false)==mock.cost,"phase transition during original cost preserves native result");
    f.reset();f.globalOnly();put32(f.world,0x90,nextPhase==6?5u:7u);
    mock.maxMutation=[&]{put32(f.world,0x90,nextPhase);};
    check(actualMaximumSource(f,0)==100.0f,"phase transition during original maximum preserves native result");
  }
  f.reset();f.globalOnly();putFloat(f.maxNode,8,160.0f);putFloat(f.auraNode,8,1.5f);
  MaximumIdentity observed;check(readMaximumIdentity(f.base,f.player,observed)&&observed.result==240.0f,"maximum replay reads global ID496 and ID848");
  putFloat(f.auraNode,8,std::numeric_limits<float>::quiet_NaN());check(actualCostSource(f,false)==mock.cost,"invalid global maximum preserves cost");
  for(const auto phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u})for(std::int32_t state=0;state<=15;++state){
    f.reset();put32(f.world,0x90,phase);put32(f.controller,0x110,static_cast<std::uint32_t>(state));
    const auto h=static_cast<std::uint8_t>(state>=10);
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u);
    const auto cost=actualCostSource(f,false,h,1);check(sameFloat(cost,night?0.0f:mock.cost),"actual cost entry captures RSI without outer scope");
    check(mock.lastPlayer==reinterpret_cast<void*>(f.player)&&mock.lastProxy==f.proxy()&&mock.lastHeavy==h&&mock.lastEmpty==1,"actual entry all cost arguments preserved");
    actualDebitSource(f,cost);check(sameFloat(mock.lastAmount,cost),"actual cost and debit requests agree");
    check(mock.costCalls==1&&mock.debitCalls==1&&mock.tickCalls==0&&mock.inputCalls==0,"no outer Tick/Input was used by actual entries");
    check(!g_frame.occupied&&g_depth==0&&g_inFlight.load()==0,"actual entry scope fully restored");
  }
  std::puts("entry capture: ordinary cost/debit CALL windows passed");
  for(const auto phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u})for(const std::uint32_t state:{0xffffffffu,10u,13u}){
    f.reset();put32(f.world,0x90,phase);put32(f.controller,0x110,state);put32(f.controller,0x328,1);
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u);
    check(sameFloat(actualCostSource(f,true),night?0.0f:mock.cost),"actual charge entry captures RDI without outer scope");
    actualDebitSource(f,3.5f,true);check(mock.lastAmount==(night?0.0f:3.5f),"actual charge debit captures RDI and XMM1");
  }
  std::puts("entry capture: charge cost/debit CALL windows passed");
  for(const auto phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u})for(std::size_t index=0;index<7;++index){
    f.reset();put32(f.world,0x90,phase);put32(f.controller,0x328,1);putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u);
    const auto before=mock.maximumCalls;const auto v=actualMaximumSource(f,index);
    check(v==(night&&index!=4?0.0f:100.0f),"actual maximum entry captures exact caller controller / requires raw receipt");
    check(mock.maximumCalls==before+1&&!g_frame.occupied,"actual maximum original called once, scope released");
  }
  f.reset();put32(f.controller,0x110,0xffffffffu);check(actualMaximumSource(f,3,nullptr,1)==0.0f,"SelectClass request byte comes from actual EBP");
  check(actualMaximumSource(f,3,nullptr,2)==100.0f,"unknown SelectClass parameter kept original");
  for(unsigned index=0;index<7;++index){
    f.reset();put32(f.controller,0x328,1);
    check(actualMaximumSource(f,index,reinterpret_cast<void*>(f.foreignController))==100.0f,"actual foreign caller register cannot use a local-looking module");
  }
  f.reset();check(actualCostSource(f,false,0,0,reinterpret_cast<void*>(f.foreignController))==mock.cost,"actual foreign RSI cannot use local player/proxy arguments");
  actualDebitSource(f,1.5f,false,0,reinterpret_cast<void*>(f.foreignController));check(mock.lastAmount==1.5f,"actual foreign debit source preserves amount");
  f.reset();put32(f.controller,0x328,1);check(actualCostSource(f,true,0,0,reinterpret_cast<void*>(f.foreignController))==mock.cost,"actual foreign RDI charge source preserved");
  for(unsigned fault=0;fault<5;++fault){
    f.reset();mock.costMutation=[&]{switch(fault){case 0:resetStaminaHookGeneration(10);break;case 1:put64(f.base,0x1c11bd0,f.otherWorld);break;case 2:put64(f.player,0x1630,991);break;case 3:setStaminaHooksActive(false);setStaminaHooksActive(true);break;default:putFloat(f.maxNode,8,101.0f);break;}};
    check(actualCostSource(f,false)==mock.cost,"actual entry getter lifecycle/source changed returns original");
    check(!g_frame.occupied&&g_depth==0,"actual entry mutation does not leave TLS");
  }
  f.reset();const auto aura=reinterpret_cast<std::uintptr_t>(f.arena)+0x2a000;put64(f.player,0x2a88,aura);put32(aura,0xc,0);mock.maximum=75.0f;
  check(actualMaximumSource(f,0)==0.0f,"actual aura-mode native maximum expression admitted at Night");
  put32(f.world,0x90,1);check(actualMaximumSource(f,0)==75.0f,"original 0.75 aura mode preserved at Day");
  f.reset();setStaminaHooksActive(false);check(actualCostSource(f,false)==mock.cost,"disabled actual entry is original");
  actualDebitSource(f,2.0f);check(mock.lastAmount==2.0f,"disabled actual debit is original");
  check(actualMaximumSource(f,0)==100.0f,"disabled actual maximum is original");
}
static unsigned pendingReceipts(){unsigned n=0;for(const auto& r:g_rawReceipts)if(r.valid)++n;return n;}
static void receiptChecks(){
  Fixture f;
  // Hardware stack-token pairing, not a manual SeedFrame: original DBB370
  // body -> production CMP stub -> production maximum entry on this thread.
  f.globalOnly();
  f.installNativeGate();putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);
  check(f.nativeGate(),"actual raw gate without outer Tick/Input accepts Night zero stamina");
  check(pendingReceipts()==0&&mock.maximumCalls==1&&!g_frame.occupied,"hardware receipt consumed exactly once");
  f.reset();putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);bool nesting=false;unsigned nested=0;
  mock.maxMutation=[&]{if(!nesting){nesting=true;check(f.nativeGate(),"nested actual native raw gate keeps its own physical token");++nested;nesting=false;}};
  check(f.nativeGate(),"outer actual raw gate survives nested native maximum call");
  check(nested==1&&mock.maximumCalls==2&&pendingReceipts()==0&&!g_frame.occupied,"nested hardware receipts do not leak or steal ancestor");
  f.uninstallNativeGate();
  // Internal state-machine negatives supplement, not replace, the hardware
  // path above; fake tokens are confined to this synthetic test process.
  auto capture=[&](std::uintptr_t token){return rawGate(reinterpret_cast<void*>(f.module),reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.player),token);};
  auto consume=[&](std::uintptr_t token){return dispatchNativeMaximum(reinterpret_cast<void*>(f.module),f.base+0xdbb3b0,0,0,0,0,token);};
  f.reset();check(capture(0x1000)&&capture(0x2000),"two distinct pending native-frame identities");
  check(consume(0x2000)==0.0f&&pendingReceipts()==1,"nested token consumes only itself");
  check(consume(0x1000)==0.0f&&pendingReceipts()==0,"ancestor token retained");check(consume(0x1000)==100.0f,"repeated token follows original");
  for(unsigned change=0;change<6;++change){
    f.reset();check(capture(0x3000),"capture before lifecycle/source negative");
    switch(change){case 0:resetStaminaHookGeneration(10);break;case 1:setStaminaHooksActive(false);setStaminaHooksActive(true);break;case 2:put64(f.base,0x1c11bd0,f.otherWorld);break;case 3:put64(f.player,0x1630,993);break;case 4:put64(f.controller,8,f.foreign);break;default:putFloat(f.maxNode,8,110.0f);break;}
    check(consume(0x3000)==100.0f&&pendingReceipts()==0,"changed generation/world/item/owner/Max invalidates receipt");
  }
  f.reset();for(unsigned n=1;n<=16;++n)check(capture(0x4000+n*0x10),"bounded independent pending token");
  const auto overrides=g_rawOverrides.load();check(!capture(0x5000)&&pendingReceipts()==16&&g_rawOverrides.load()==overrides,"capacity fails original without phantom override or ancestor eviction");
  check(resetStaminaHookGeneration(10)&&pendingReceipts()==0,"same numeric generation reset clears all current-thread pending tokens");
  check(capture(0x6000),"capture before stop");check(stopStaminaHooks()&&pendingReceipts()==0,"stop invalidates pending receipt");
}
static int io(const char* hex){
  const auto data=hexBytes(hex);if(data.size()!=16){std::fprintf(stderr,"--io-hex requires exactly 16 bytes\n");return 2;}
  Fixture f;float cost=0.0f,current=0.0f;std::memcpy(&cost,data.data()+4,4);std::memcpy(&current,data.data()+8,4);
  mock.cost=cost;putFloat(f.module,0x10,current);putFloat(f.foreignModule,0x10,current);put8(f.module,0x20,data[12]);put8(f.foreignModule,0x20,data[12]);
  put32(f.controller,0x110,data[2]);put32(f.controller,0x328,data[3]==1?1:0);put8(f.controller,0x10,data[15]);
  put32(f.world,0x90,data[0]==2?6:data[0]==1?1:8);
  prepareEntrySources(f);f.installNativeGate();float result=0.0f;bool gate=false;
  void* const p=reinterpret_cast<void*>(data[1]?f.player:f.foreign);
  void* const c=reinterpret_cast<void*>(data[1]?f.controller:f.foreignController);
  if(data[3]<2){
    f.tick([&]{result=actualCostSource(f,data[3]==1,data[14],data[13],c,p);gate=f.nativeGate(c);},c);
  }else{
    f.input(0x23,[&]{result=f.cost(0xdb1ea6,data[14],data[13],p);gate=f.nativeGate(c);});
  }
  f.uninstallNativeGate();
  const auto bytes=floatBits(result);const auto d=staminaHookDiagnostics();
  std::printf("cost_hex=%02x%02x%02x%02x\ngate=%u\noriginal_cost_calls=%u\noriginal_max_calls=%u\ncost_overrides=%llu\navailability_overrides=%llu\nraw_gate_overrides=%llu\nfixture_only=1\ngame_calls=0\n",
    bytes&255,(bytes>>8)&255,(bytes>>16)&255,(bytes>>24)&255,gate?1:0,mock.costCalls,mock.maximumCalls,
    static_cast<unsigned long long>(d.costOverrides),static_cast<unsigned long long>(d.availabilityOverrides),static_cast<unsigned long long>(d.rawGateOverrides));
  return 0;
}
int main(int argc,char** argv){
  if(argc==3&&std::string(argv[1])=="--io-hex")return io(argv[2]);
  assert(argc==1);actualEntryChecks();receiptChecks();Fixture f;
  // Exact production typed dispatchers, original argument preservation, no
  // multiplier accumulation for light/heavy/charged states and empty swings.
  for(std::int32_t state=0;state<=15;++state)for(std::uint8_t empty:{0u,1u}){
    f.reset();put32(f.controller,0x110,static_cast<std::uint32_t>(state));const auto h=static_cast<std::uint8_t>(state>=10);
    const auto before=floatBits(getFloat(f.module,0x10));
    f.tick([&]{const auto c=f.cost(0xdc80e0,h,empty);check(c==0.0f,"Night cost zero");f.debit(c);check(f.maximum(0xdc8127)==0.0f,"Night queue gate zero");});
    check(mock.costCalls==1&&mock.debitCalls==1&&mock.maximumCalls==1,"each original exactly once");
    check(mock.lastHeavy==h&&mock.lastEmpty==empty,"both byte parameters passthrough");
    check(mock.lastProxy==f.proxy()&&mock.lastPlayer==reinterpret_cast<void*>(f.player),"native player/proxy passthrough");
    check(mock.lastReason==0&&mock.lastAmount==0.0f,"zero request sent to original debit");
    check(floatBits(getFloat(f.module,0x10))==before,"Night current stamina unchanged");
  }
  f.reset();put32(f.controller,0x328,1);put32(f.controller,0x110,0xffffffffu);putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);
  f.tick([&]{for(unsigned i=0;i<8;++i){check(f.cost(0xdbfb06)==0.0f,"continuous charge free");f.debit(3.25f,0xdbfb4a);check(f.maximum(0xdbfb70)==0.0f,"zero-stamina charge continues");check(f.maximum(0xdbfcbf)==0.0f,"zero-stamina charge release retains native non-stamina timing");}});
  check(mock.costCalls==8&&mock.debitCalls==8&&mock.maximumCalls==16,"continuous calls once, no repeated multiplier");check(getFloat(f.module,0x10)==0.0f,"zero stays zero");
  for(const auto phase:{1u,8u}){
    f.reset();put32(f.world,0x90,phase);putFloat(f.module,0x10,50.0f);
    f.tick([&]{check(sameFloat(f.cost(),mock.cost),"Day/Unknown original cost");f.debit(2.75f);check(sameFloat(f.maximum(),mock.maximum),"Day/Unknown original maximum");});
    check(mock.lastAmount==2.75f&&getFloat(f.module,0x10)==47.25f,"Day/Unknown original debit executes");
  }
  // Preserve unsupported callers (including the real throw/rope/jump/UI
  // sites), reasons, noncanonical inventory objects, fists, and other items.
  f.reset();f.tick([&]{for(const auto ra:{0xdb1ea6u,0xdb2854u,0xdc4a6bu,0xdbe72cu,0x123456u})check(sameFloat(f.cost(ra),mock.cost),"unsupported cost source original");
    for(const auto ra:{0xdb1ed1u,0xdb287fu,0x123456u}){f.debit(1.0f,ra);check(mock.lastAmount==1.0f,"unsupported debit source original");}
    for(const auto ra:{0xdc4a6bu,0xdbe72cu,0x123456u})check(sameFloat(f.maximum(ra),mock.maximum),"special/UI maximum original");
    f.debit(1.0f,0xdc80ff,3);check(mock.lastReason==3&&mock.lastAmount==1.0f,"other debit reason unchanged");
    check(sameFloat(reinterpret_cast<SwingCost>(&DyingLightStaminaCostEntry)(reinterpret_cast<void*>(f.player),f.proxy(),0,0),mock.cost),"actual detour unknown native return address original");});
  for(const auto type:{10u,18u,114u}){f.reset();put32(f.desc0,0x78,type<<8);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"fists/nonmelee cost original");check(sameFloat(f.maximum(),mock.maximum),"fists/nonmelee gate original");});}
  for(const auto state:{16u,17u,18u,19u,20u,21u,22u,23u}){f.reset();put32(f.controller,0x110,state);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"special attack class cost original");check(sameFloat(f.maximum(),mock.maximum),"special attack class gate original");});}
  f.reset();put64(f.item0,0,f.base+kInventoryItemVptr+8);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"wrong InventoryItem vptr original");});
  f.reset();put64(f.item0,0x58,f.base+GameLayout::proxyVtableRva+8);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"wrong proxy vptr original");});
  f.reset();put64(f.desc0,0,f.base+kMeleeDescVptr+8);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"derived/unknown descriptor original");});
  f.reset();put64(f.item0,0x70,f.alternate);f.tick([&]{check(f.cost()==0.0f,"canonical alternate descriptor accepted");});
  f.reset();put64(f.item0,0x70,f.alternate);put32(f.alternate,0x78,10u<<8);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"mixed alternate fist descriptor original");});
  f.reset();put64(f.base,GameLayout::playerVtableRva+0x798,f.base+0x9fb390);f.tick([&]{check(sameFloat(f.cost(),mock.cost),"changed native equipped getter binding original");});put64(f.base,GameLayout::playerVtableRva+0x798,f.base+0x9fb370);
  f.reset();f.tick([&]{check(sameFloat(f.cost(0xdc80e0,0,0,reinterpret_cast<void*>(f.foreign)),mock.cost),"foreign player parameter original");f.debit(3.0f,0xdc80ff,0,reinterpret_cast<void*>(f.foreign));check(mock.lastAmount==3.0f,"foreign debit original");check(sameFloat(f.maximum(0xdb9bff,reinterpret_cast<void*>(f.foreignModule)),mock.maximum),"foreign stamina module original");});
  f.reset();f.tick([&]{check(sameFloat(f.cost(),mock.cost),"foreign outer controller denies local-looking cost");},reinterpret_cast<void*>(f.foreignController));
  for(const auto fault:{0u,1u,2u,3u,4u,5u}){
    f.reset();switch(fault){case 0:put64(f.handle,0x50,0);break;case 1:put64(f.controller,8,f.foreign);break;case 2:put64(f.module,8,f.foreign);break;case 3:put64(f.player,0xc10,f.foreignController);break;case 4:put64(f.module,0,f.base+0x1729620);break;default:put64(f.player,0x1630,0);break;}
    f.tick([&]{check(sameFloat(f.cost(),mock.cost),"expired/other-module source original");});
  }
  // No arithmetic cleanup of invalid float values; preserve original ABI bits.
  for(const float value:{-3.0f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
    f.reset();mock.cost=value;f.tick([&]{check(sameFloat(f.cost(),value),"invalid original cost bits preserved");f.debit(value);check(sameFloat(mock.lastAmount,value),"invalid debit bits preserved");});
  }
  for(const float value:{-3.0f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
    f.reset();mock.maximum=value;putFloat(f.maxNode,8,value);f.tick([&]{check(sameFloat(f.maximum(),value),"invalid native maximum semantics preserved");check(!rawGate(reinterpret_cast<void*>(f.module),reinterpret_cast<void*>(f.controller),reinterpret_cast<void*>(f.player)),"invalid maximum cannot bypass raw drained gate");});
  }
  f.reset();mock.maximum=0.0f;putFloat(f.maxNode,8,0.0f);f.tick([&]{check(f.maximum()==0.0f,"genuine Max0 remains zero");check(f.cost()==0.0f,"valid no-cost Max0 still eligible at Night");});
  for(unsigned mutation=0;mutation<10;++mutation){
    f.reset();mock.costMutation=[&]{switch(mutation){case 0:resetStaminaHookGeneration(11);break;case 1:resetStaminaHookGeneration(10);break;case 2:setStaminaHooksActive(false);setStaminaHooksActive(true);break;case 3:put64(f.base,0x1c11bd0,f.otherWorld);break;case 4:put32(f.world,0x90,1);break;case 5:put64(f.player,0x1630,999);break;case 6:put64(f.controller,8,f.foreign);break;case 7:put64(f.player,0xc10,f.foreignController);break;case 8:put32(f.desc0,0x78,12u<<8);break;default:putFloat(f.maxNode,8,110.0f);break;}};
    f.tick([&]{check(sameFloat(f.cost(),mock.cost),"getter source/phase/generation changed: original cost");});
  }
  f.reset();mock.costMutation=[&]{f.image[0xdc80e0]^=1;};f.tick([&]{check(sameFloat(f.cost(),mock.cost),"caller bytes changed during original getter");});std::memcpy(f.image+0xdc80db,kSwingCostCall,sizeof(kSwingCostCall));
  f.reset();mock.maxMutation=[&]{put32(f.world,0x90,8);};f.tick([&]{check(f.maximum()==100.0f,"world changed during original maximum");});
  f.reset();f.tick([&]{setStaminaHooksActive(false);f.debit(2.0f);check(mock.lastAmount==2.0f,"disable within frame returns original");setStaminaHooksActive(true);check(sameFloat(f.cost(),mock.cost),"reenable does not revive old frame");});
  f.reset();f.input(0x23,[&]{check(sameFloat(f.cost(),mock.cost),"jump/special input not attributed");},0.625f,0x1122334455667788ull);check(mock.lastAction==0x23&&sameFloat(mock.lastInput,0.625f)&&mock.lastOpaque==0x1122334455667788ull,"input ABI parameters preserved");
  f.reset();f.input(0x9f,[&]{check(f.maximum(0xdc66e4)==0.0f,"light input actual gate");});
  f.reset();f.input(0xa0,[&]{check(f.maximum(0xdc6955)==0.0f,"heavy input actual gate");});
  // Production assembly/MinHook and exact self-owned DBB370 body: all three
  // stamina states, source changes, original non-stamina early return.
  f.reset();f.installNativeGate();
  for(const auto phase:{0u,1u,2u,3u,4u,5u,6u,7u,8u})for(const float current:{50.0f,0.1f,0.0f})for(const std::uint8_t drained:{0u,1u}){
    f.reset();put32(f.world,0x90,phase);putFloat(f.module,0x10,current);put8(f.module,0x20,drained);
    std::array<std::uint8_t,40> saved{};std::memcpy(saved.data(),reinterpret_cast<const void*>(f.module),saved.size());bool admitted=false;
    f.tick([&]{admitted=f.nativeGate();});const bool baseline=drained==0&&current>0.0f;
    const bool night=(phase==0u)||(phase>=2u&&phase<=7u);
    check(admitted==(night||baseline),"actual raw CMP+maximum gate Night/Day/Unknown matrix");
    check(std::memcmp(saved.data(),reinterpret_cast<const void*>(f.module),saved.size())==0,"native raw gate never writes module");
  }
  f.reset();mock.nonStaminaAllowed=false;putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);const auto beforeRaw=g_rawComparisons.load();f.tick([&]{check(!f.nativeGate(),"non-stamina native early return retained");});check(g_rawComparisons.load()==beforeRaw,"early rejection never invokes stamina stub");
  f.reset();putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);mock.maximum=std::numeric_limits<float>::quiet_NaN();putFloat(f.maxNode,8,mock.maximum);f.tick([&]{check(!f.nativeGate(),"invalid Max at raw predecessor follows original drained rejection");});
  f.reset();putFloat(f.module,0x10,0.0f);put8(f.module,0x20,1);mock.maxMutation=[&]{put64(f.base,0x1c11bd0,f.otherWorld);};f.tick([&]{check(!f.nativeGate(),"world changed in native maximum returns original after raw stub");});
  f.uninstallNativeGate();
  // Stop never frees a trampoline while a production call holds the read lock.
  f.reset();f.tick([&]{check(!stopStaminaHooks(),"stop during live detour is retryable");check(g_state.load()==StaminaHookState::Stopping,"stopping state observable");check(!resetStaminaHookGeneration(22),"no generation reset while stopping");check(sameFloat(f.cost(),mock.cost),"stopping preserves original cost");});
  check(stopStaminaHooks()&&stopStaminaHooks(),"retry stop and idempotent stop");check(g_inFlight.load()==0&&g_depth==0,"no in-flight call leaked");
  const auto d=staminaHookDiagnostics();check(d.costOriginalCalls>0&&d.debitOriginalCalls>0&&d.maximumOriginalCalls>0&&d.rawGateComparisons>0,"independent original/gate diagnostics");
  std::printf("production stamina runtime assertions: %u passed; self-owned originals/native fragments only; game_calls=0\n",checks);
}

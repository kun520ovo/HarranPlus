// Included inside game_hooks.cpp's private namespace after its native helpers.
// Original PlayerDI interfaces and setter are pinned in health_lock_guards.hpp.
thread_local bool g_healthBusy=false;
thread_local bool g_dayRegenSuppressCap=false;
thread_local std::uintptr_t g_healthUpdatePlayer=0;
enum class DayRegenPhase : std::uint8_t { Full = 0, Waiting = 1, Regenerating = 2 };
struct DayRegenState {
  std::uint64_t generation = 0;
  std::uintptr_t player = 0;
  std::uintptr_t world = 0;
  std::uint64_t lastTickUs = 0;
  double waitedSeconds = 0.0;
  DayRegenPhase phase = DayRegenPhase::Full;
  bool paused = false;
};
SRWLOCK g_dayRegenLock = SRWLOCK_INIT;
DayRegenState g_dayRegen{};
using DayRegenClockFn = std::uint64_t (*)() noexcept;
std::atomic<DayRegenClockFn> g_dayRegenClock{nullptr};
std::uint64_t dayRegenNowUs() noexcept {
  if (const auto custom = g_dayRegenClock.load(std::memory_order_acquire)) return custom();
  static std::atomic<std::int64_t> frequency{0};
  std::int64_t freq = frequency.load(std::memory_order_relaxed);
  if (freq == 0) {
    LARGE_INTEGER f{};
    if (QueryPerformanceFrequency(&f) && f.QuadPart > 0) {
      freq = f.QuadPart;
      frequency.store(freq, std::memory_order_relaxed);
    }
  }
  LARGE_INTEGER counter{};
  if (freq <= 0 || !QueryPerformanceCounter(&counter)) return GetTickCount64() * 1000ULL;
  const auto sec = static_cast<std::uint64_t>(counter.QuadPart / freq);
  const auto rem = static_cast<std::uint64_t>(counter.QuadPart % freq);
  return sec * 1000000ULL + (rem * 1000000ULL) / static_cast<std::uint64_t>(freq);
}
void resetDayRegenState() noexcept {
  hook_common::ExclusiveLock lock{g_dayRegenLock};
  g_dayRegen = DayRegenState{};
}
struct HealthBusyScope {
  bool old=g_healthBusy;
  explicit HealthBusyScope(bool block=true){g_healthBusy=old||block;}
  ~HealthBusyScope(){g_healthBusy=old;}
};
struct HealthFrame {
  std::uintptr_t player=0,variable=0,dyingModule=0,deathModule=0;
  PhaseSample phase;
  SelectedSkillSnapshot skills;
  float health=0,maximum=0;
  float maximumBonus=0;
  std::array<float,4> maximumSkills{};
};
bool healthSlot(std::uintptr_t base,std::uintptr_t table,std::uintptr_t slot,std::uintptr_t rva) noexcept {
  std::uintptr_t function=0;
  return hook_common::readField(table,slot,function)&&function==base+rva;
}
bool readLivingLocalBase(std::uintptr_t base,std::uintptr_t player,policy::WorldPhase expectedPhase,
                         PhaseSample& phaseOut,float& healthOut,
                         std::uintptr_t& dyingModule,std::uintptr_t& deathModule) noexcept {
  const auto local=freshLocalPlayer(base);
  if(!modifiersEnabled()||!local||*local!=player)return false;
  phaseOut=currentPhase(base);
  if(!phaseOut.isReadable||phaseOut.phase!=expectedPhase)return false;
  std::uintptr_t table=0,observer=0,deadObject=0;
  std::uint8_t dying=0,deathActive=0,deathComplete=0,localFlag=0;
  return hook_common::readField(player,0x50,localFlag)&&localFlag==1&&
      hook_common::readField(player,0,table)&&
      healthSlot(base,table,0x148,GameLayout::healthMaximumRva)&&
      healthSlot(base,table,0x638,0x9fb340)&&healthSlot(base,table,0x128,0xbceb70)&&
      hook_common::readField(player,0x125c,healthOut)&&std::isfinite(healthOut)&&healthOut>0.0f&&
      hook_common::readField(player,0x2f30,observer)&&hook_common::readField(player,0x2f38,deadObject)&&!(observer&&deadObject)&&
      hook_common::readField(player,0xba8,dyingModule)&&dyingModule&&
      hook_common::readField(dyingModule,0x10,dying)&&!dying&&
      hook_common::readField(player,0xbc8,deathModule)&&deathModule&&
      hook_common::readField(deathModule,0x10,deathActive)&&
      hook_common::readField(deathModule,0xd0,deathComplete)&&!(deathActive&&deathComplete);
}
bool livingLocalHealth(std::uintptr_t base,std::uintptr_t player,HealthFrame& frame) noexcept {
  if(!policy::FixedRules::nightFullHealth)return false;
  frame.player=player;
  std::uintptr_t variableTable=0;
  if(!readLivingLocalBase(base,player,policy::WorldPhase::Night,frame.phase,frame.health,frame.dyingModule,frame.deathModule))return false;
  const auto selected=freshSelectedSkillSnapshot(base,player);
  if(!selected||!checkedAddress(player,GameLayout::healthVariableOffset,frame.variable)||
     !hook_common::readField(frame.variable,0,variableTable)||variableTable!=base+GameLayout::healthVariableVtableRva||
     !healthSlot(base,variableTable,0x20,GameLayout::healthSetRva)||
     !hook_common::readField(player,0x286c,frame.maximumBonus)||!std::isfinite(frame.maximumBonus))return false;
  for(std::size_t n=0;n<frame.maximumSkills.size();++n){
    std::uintptr_t node=0;
    if(!isReadableSkillValue(selected->table,702+static_cast<std::int32_t>(n))||
       !hook_common::readField(selected->entries,(702+n)*sizeof(std::uintptr_t),node)||
       !hook_common::readField(node,8,frame.maximumSkills[n])||!std::isfinite(frame.maximumSkills[n]))return false;
  }
  frame.skills=*selected;return true;
}
bool sameHealthFrame(std::uintptr_t base,const HealthFrame& before) noexcept {
  HealthFrame after;
  return livingLocalHealth(base,before.player,after)&&after.variable==before.variable&&
    after.dyingModule==before.dyingModule&&after.deathModule==before.deathModule&&
    after.phase.worldObject==before.phase.worldObject&&after.phase.rawPhase==before.phase.rawPhase&&
    after.health==before.health&&after.maximumBonus==before.maximumBonus&&
    after.maximumSkills==before.maximumSkills&&sameSelectedSkillSnapshot(after.skills,before.skills);
}
bool healthGuardsMatch(std::uintptr_t base) noexcept {
  return matchesNativeGuard(base,NativeGuardSite::HealthMaximum)&&
         matchesNativeGuard(base,NativeGuardSite::HealthCurrent)&&
         matchesNativeGuard(base,NativeGuardSite::HealthDead);
}
bool healthMaximum(std::uintptr_t base,std::uintptr_t player,float& result) noexcept {
  const auto fn=reinterpret_cast<HealthMaximum>(base+GameLayout::healthMaximumRva);
  return hook_common::sehCall(fn,&result,reinterpret_cast<void*>(player),-1)&&
         std::isfinite(result)&&result>0.0f;
}
bool fullHealthFrame(std::uintptr_t base,std::uintptr_t player,HealthFrame& frame) noexcept {
  // Effective maximum includes native bonus/special-mode selection; do not
  // write max HP or synthesize a maximum from only one skill-table row.
  return livingLocalHealth(base,player,frame)&&healthGuardsMatch(base)&&
         healthMaximum(base,player,frame.maximum)&&sameHealthFrame(base,frame);
}
bool synchronizeNightHealth(void* playerObject) noexcept {
  if(g_healthBusy)return false;
  HealthBusyScope busy;
  const auto base=g_moduleBase.load(std::memory_order_acquire);
  HealthFrame frame;
  if(!fullHealthFrame(base,reinterpret_cast<std::uintptr_t>(playerObject),frame))return false;
  if(frame.health==frame.maximum)return true;
  original<HealthSet>(kHealthSetIndex)(reinterpret_cast<void*>(frame.variable),frame.maximum,false);
  g_originalCalls.fetch_add(1,std::memory_order_relaxed);
  float actual=0;
  if(hook_common::readField(frame.player,0x125c,actual)&&actual==frame.maximum){
    g_healthSynchronizations.fetch_add(1,std::memory_order_relaxed);
    return true;
  }
  return false;
}
void completeDayRegenIfFull(void* playerObject) noexcept;
__declspec(noinline) void __fastcall hookHealthSet(void* variable,float requested,bool triggerDeath) {
  const auto caller=DLE_RETURN_ADDRESS();
  CallScope call;
  auto value=requested;
  std::uintptr_t healedPlayer = 0;
  const auto base=g_moduleBase.load(std::memory_order_acquire);
  const bool forcedZero=!triggerDeath&&requested==0.0f&&
    ((caller==base+0xba8ff6&&matchesNativeGuard(base,NativeGuardSite::HealthForcedDeathCall))||
     (caller==base+0xbca11a&&matchesNativeGuard(base,NativeGuardSite::HealthForcedStateCall)));
  if(!forcedZero&&!g_healthBusy&&std::isfinite(requested)){
    const auto local=freshLocalPlayer(base);
    if(local&&reinterpret_cast<std::uintptr_t>(variable)==*local+GameLayout::healthVariableOffset){
      HealthBusyScope busy;HealthFrame frame;
      if(fullHealthFrame(base,*local,frame)){
        value=frame.maximum;
        if(value!=requested)g_healthLockedWrites.fetch_add(1,std::memory_order_relaxed);
      } else if (modifiersEnabled()) {
        const auto phase = currentPhase(base).phase;
        if (phase == policy::WorldPhase::Night) g_healthRejects.fetch_add(1,std::memory_order_relaxed);
        float previousHp = 0.0f;
        if (phase == policy::WorldPhase::Day && hook_common::readField(*local, 0x125c, previousHp) &&
            previousHp > 0.0f && requested > previousHp) healedPlayer = *local;
      }
    }
  }
  // Original setter performs clamping and its death test on the final stored
  // value. Never modify HP directly, resurrect a dead actor, or change caller flags.
  {
    HealthBusyScope busy;
    original<HealthSet>(kHealthSetIndex)(variable,value,triggerDeath);
    g_originalCalls.fetch_add(1,std::memory_order_relaxed);
  }
  if (healedPlayer) completeDayRegenIfFull(reinterpret_cast<void*>(healedPlayer));
}
bool readLivingLocalDayHealth(std::uintptr_t base, std::uintptr_t player,
                              PhaseSample& phaseOut, float& currentHp, float& maximumHp) noexcept {
  std::uintptr_t dyingModule = 0, deathModule = 0;
  if (!readLivingLocalBase(base, player, policy::WorldPhase::Day, phaseOut, currentHp, dyingModule, deathModule) ||
      !healthGuardsMatch(base)) return false;
  HealthBusyScope busy;
  if (!healthMaximum(base, player, maximumHp)) return false;
  const auto localAfter = freshLocalPlayer(base);
  const auto phaseAfter = currentPhase(base);
  return modifiersEnabled() && localAfter && *localAfter == player &&
         phaseAfter.isReadable && phaseAfter.worldObject == phaseOut.worldObject &&
         phaseAfter.phase == policy::WorldPhase::Day;
}
// 白天首次受伤后等待 healingDelaySeconds（2.0s）再开始回血；期间及回血过程中再次受伤均不重置/不中断，直至回满 100%。
bool evaluateDayRegenSuppress(void* playerObject) noexcept {
  if (policy::FixedRules::healingDelaySeconds <= 0.0 || g_healthBusy || !modifiersEnabled()) return false;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  const auto player = reinterpret_cast<std::uintptr_t>(playerObject);
  const auto local = freshLocalPlayer(base);
  if (!local || *local != player) return false;
  const auto phaseNow = currentPhase(base);
  if (!phaseNow.isReadable || phaseNow.phase != policy::WorldPhase::Day) {
    if (phaseNow.isReadable && phaseNow.phase == policy::WorldPhase::Night) resetDayRegenState();
    return false;
  }
  PhaseSample phase;
  float currentHp = 0.0f, maximumHp = 0.0f;
  if (!readLivingLocalDayHealth(base, player, phase, currentHp, maximumHp)) {
    resetDayRegenState();
    return false;
  }
  const auto nowUs = dayRegenNowUs();
  hook_common::ExclusiveLock lock{g_dayRegenLock};
  if (!modifiersEnabled()) return false;
  const auto generation = g_generation.load(std::memory_order_acquire);
  if (g_dayRegen.paused) return true;
  if (g_dayRegen.generation != generation || g_dayRegen.player != player ||
      g_dayRegen.world != phase.worldObject) {
    g_dayRegen = {generation, player, phase.worldObject, nowUs, 0.0, DayRegenPhase::Full};
  }
  bool suppress = false;
  if (currentHp >= maximumHp - 1e-4f) {
    g_dayRegen.phase = DayRegenPhase::Full;
    g_dayRegen.waitedSeconds = 0.0;
    g_dayRegen.lastTickUs = nowUs;
  } else if (g_dayRegen.phase == DayRegenPhase::Full) {
    g_dayRegen.phase = DayRegenPhase::Waiting;
    g_dayRegen.waitedSeconds = 0.0;
    g_dayRegen.lastTickUs = nowUs;
    suppress = true;
  } else if (g_dayRegen.phase == DayRegenPhase::Waiting) {
    double deltaSec = nowUs >= g_dayRegen.lastTickUs
        ? static_cast<double>(nowUs - g_dayRegen.lastTickUs) / 1000000.0 : 0.0;
    g_dayRegen.lastTickUs = nowUs;
    // 超过 250ms 的帧间隔视作暂停/切屏/读档，不计入等待时间。
    if (deltaSec > 0.25) deltaSec = 0.0;
    g_dayRegen.waitedSeconds += deltaSec;
    if (g_dayRegen.waitedSeconds + 1e-6 >= policy::FixedRules::healingDelaySeconds) {
      g_dayRegen.phase = DayRegenPhase::Regenerating;
    } else {
      suppress = true;
    }
  } else {
    g_dayRegen.lastTickUs = nowUs;
  }
  return suppress;
}
void completeDayRegenIfFull(void* playerObject) noexcept {
  if (policy::FixedRules::healingDelaySeconds <= 0.0 || g_healthBusy || !modifiersEnabled()) return;
  const auto base = g_moduleBase.load(std::memory_order_acquire);
  const auto player = reinterpret_cast<std::uintptr_t>(playerObject);
  PhaseSample phase;
  float currentHp = 0.0f, maximumHp = 0.0f;
  if (!readLivingLocalDayHealth(base, player, phase, currentHp, maximumHp) || currentHp < maximumHp - 1e-4f) return;
  hook_common::ExclusiveLock lock{g_dayRegenLock};
  if (modifiersEnabled() && !g_dayRegen.paused && g_dayRegen.player == player && g_dayRegen.world == phase.worldObject) {
    g_dayRegen.phase = DayRegenPhase::Full;
    g_dayRegen.waitedSeconds = 0.0;
  }
}
__declspec(noinline) void __fastcall hookHealthUpdate(void* player) {
  CallScope call;g_healthUpdates.fetch_add(1,std::memory_order_relaxed);
  const bool beganEligible=synchronizeNightHealth(player);
  const bool suppressDayRegen=!beganEligible&&evaluateDayRegenSuppress(player);
  {
    HealthBusyScope nativeScope(!beganEligible);
    const bool previousSuppress=g_dayRegenSuppressCap;
    const auto previousPlayer=g_healthUpdatePlayer;
    g_dayRegenSuppressCap=suppressDayRegen;
    g_healthUpdatePlayer=reinterpret_cast<std::uintptr_t>(player);
    original<HealthUpdate>(kHealthUpdateIndex)(player);
    g_healthUpdatePlayer=previousPlayer;
    g_dayRegenSuppressCap=previousSuppress;
    g_originalCalls.fetch_add(1,std::memory_order_relaxed);
  }
  // Do not convert native zero-HP/revival/load progress into a new lock in the
  // same callback. Such actors need a fresh living frame on the next update.
  if(beganEligible)synchronizeNightHealth(player);
  else if(!suppressDayRegen)completeDayRegenIfFull(player);
}

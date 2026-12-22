#include "../../src/policy/policy_core.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>

#ifdef NDEBUG
#error policy_tests requires active assertions; remove NDEBUG
#endif

namespace dp = dying_light::policy;
namespace {

void near(double actual, double expected) {
  assert(std::isfinite(actual));
  assert(std::abs(actual - expected) <= 1e-10 * std::max(1.0, std::abs(expected)));
}

double value(const std::optional<double>& result) {
  assert(result);
  return *result;
}

dp::Baseline originalBaseline() {
  // 仅为工装的抽象样本值，不表示真实游戏参数或布局。
  dp::Baseline result;
  result.grapple = {10.0, 0.5, 5.0, 8.0};
  result.uv = {20.0, 3.0, 2.0, 4.0, 6.0, 8.0, 10.0, 12.0};
  result.flashlight = {5.0, 7.0, 9.0};
  return result;
}

dp::SessionFrame frame(dp::Generation generation, double seconds,
                        dp::WorldPhase phase = dp::WorldPhase::Day) {
  return {generation, phase, seconds, true, false};
}

void testFixedProfilesAndCycles() {
  const auto original = originalBaseline();
  dp::PolicyCore core;
  assert(!core.reset(0));
  assert(!core.effective(0));
  assert(core.reset(1));
  assert(core.observe(frame(1, 0.0)) == dp::ObserveStatus::NoBaseline);
  assert(core.bindBaseline(1, original));
  auto altered = original;
  altered.grapple.rangeMeters = 999.0;
  assert(!core.bindBaseline(1, altered));
  assert(!core.rebuild(1, altered));
  assert(core.baseline(1));
  near(core.baseline(1)->grapple.rangeMeters, 10.0);

  double seconds = 0.0;
  for (int cycle = 0; cycle < 120; ++cycle) {
    for (const auto phase : {dp::WorldPhase::Day, dp::WorldPhase::Night,
                            dp::WorldPhase::Unknown}) {
      assert(core.observe(frame(1, seconds++, phase)) == dp::ObserveStatus::Active);
      const auto result = core.effective(1);
      assert(result);
      assert(result->observedPhase == phase);
      const bool night = phase == dp::WorldPhase::Night;
      assert(result->isNight == night);
      assert(result->grapple.storedUses == 3);
      near(result->grapple.rangeMeters, 30.0);
      near(result->grapple.rechargeUsesPerSecond, 1.5);
      near(result->grapple.cooldownSeconds, 0.0);
      near(result->grapple.staminaCost, 0.0);
      assert(result->grapple.hasUnlimitedUses == night);
      assert(result->grapple.shouldSkipRechargeWait == night);
      near(result->uv.durationSeconds, night ? 60.0 : 20.0);
      near(result->uv.drainPerSecond, night ? 1.0 : 3.0);
      near(result->uv.rechargePerSecond, night ? 6.0 : 2.0);
      near(result->uv.recoveryPerSecond, night ? 12.0 : 4.0);
      near(result->uv.brightness, 6.0);
      near(result->uv.rangeMeters, 8.0);
      near(result->uv.beamRange, 10.0);
      near(result->uv.volatileSuppression, night ? 15.0 : 12.0);
      near(result->flashlight.brightness, phase == dp::WorldPhase::Unknown ? 5.0 : 7.5);
      near(result->flashlight.rangeMeters, phase == dp::WorldPhase::Unknown ? 7.0 : 10.5);
      near(result->flashlight.beamRange, phase == dp::WorldPhase::Unknown ? 9.0 : 11.25);
      near(value(core.ammoConsumption(1, 2.0, true)), night ? 0.0 : 2.0);
      near(value(core.durabilityLoss(1, 8.0)), night ? 0.0 : 8.0);
      near(value(core.knockback(1, dp::AttackKind::Kick, 7.0, true)), 7.0); // 最新方案正式取消击退增强。
    }
  }
  assert(core.rebuild(2, original));
  assert(!core.effective(1));
  assert(!core.ammoCapacity(1, 90));
  assert(core.observe(frame(1, 1.0, dp::WorldPhase::Night)) == dp::ObserveStatus::StaleGeneration);
  assert(!core.notifyDamage(1));
  assert(core.observe(frame(2, 0.0, dp::WorldPhase::Unknown)) == dp::ObserveStatus::Active);
  assert(!core.effective(2)->isNight);
  near(core.effective(2)->grapple.rangeMeters, 30.0);
  assert(!core.baseline(1));
  assert(!core.reset(1));
}

void testAllActionRules() {
  dp::PolicyCore core;
  assert(core.rebuild(1, originalBaseline()));
  for (const auto phase : {dp::WorldPhase::Unknown, dp::WorldPhase::Day,
                          dp::WorldPhase::Night}) {
    assert(core.observe(frame(1, static_cast<double>(static_cast<int>(phase)), phase)) ==
           dp::ObserveStatus::Active);
    for (const auto action : {dp::StaminaAction::Run, dp::StaminaAction::Jump,
                              dp::StaminaAction::Dropkick, dp::StaminaAction::GrappleKick,
                              dp::StaminaAction::Slide, dp::StaminaAction::JumpAttack,
                              dp::StaminaAction::ShieldAttack, dp::StaminaAction::OtherParkour,
                              dp::StaminaAction::Grapple}) {
      near(value(core.staminaCost(1, action, 25.0)), 0.0);
    }
    near(value(core.staminaCost(1, dp::StaminaAction::OrdinaryWeaponSwing, 25.0)), phase == dp::WorldPhase::Night ? 0.0 : 25.0);
    near(value(core.staminaCost(1, dp::StaminaAction::Other, 25.0)), 25.0);
    for (const auto attack : {dp::AttackKind::Kick, dp::AttackKind::Dropkick,
                              dp::AttackKind::GrappleKick}) {
      near(value(core.attackDamage(1, attack, 13.0)), 65.0);
      near(value(core.knockback(1, attack, 3.0, true)), 3.0); // 日夜均保留原版。
      near(value(core.knockback(1, attack, 3.0, false)), 3.0);
      near(value(core.knockback(1, attack, 0.0, false)), 0.0);
    }
    for (const auto attack : {dp::AttackKind::OrdinaryWeapon, dp::AttackKind::Other}) {
      near(value(core.attackDamage(1, attack, 13.0)), 13.0);
      near(value(core.knockback(1, attack, 3.0, true)), 3.0);
    }
    near(value(core.damage(1, dp::DamageSource::NormalFall, 100.0)), 0.0);
    for (const auto source : {dp::DamageSource::OutOfBounds, dp::DamageSource::StoryDeath,
                              dp::DamageSource::ForcedDeathZone, dp::DamageSource::Explosion,
                              dp::DamageSource::Fire, dp::DamageSource::Poison,
                              dp::DamageSource::EnemyAttack, dp::DamageSource::Suffocation,
                              dp::DamageSource::Other}) {
      near(value(core.damage(1, source, 100.0)), 100.0);
    }
    for (const auto kind : {dp::InteractionKind::OrdinaryContainer,
                            dp::InteractionKind::OrdinaryCorpse,
                            dp::InteractionKind::OrdinarySupplyPoint}) {
      near(value(core.searchDuration(1, kind, 9.0)), 3.0);
    }
    for (const auto kind : {dp::InteractionKind::Lockpicking, dp::InteractionKind::Quest,
                            dp::InteractionKind::Story, dp::InteractionKind::Mechanism,
                            dp::InteractionKind::Other}) {
      near(value(core.searchDuration(1, kind, 9.0)), 9.0);
    }
    near(value(core.craftDuration(1, 5.0, true)), 0.0);
    near(value(core.craftDuration(1, 5.0, false)), 5.0);
    // 枪弹、箭、弩箭、特殊与爆炸物均走同一个容量接口。
    for (std::uint64_t original : {90ULL, 180ULL, 72ULL, 15ULL, 30ULL, 7ULL, 11ULL}) {
      assert(core.ammoCapacity(1, original).value() == original * 5);
    }
    assert(core.inventoryCapacity(1, 14).value() == 42);
    assert(core.inventoryCapacity(1, 99).value() == 297);
    assert(core.ammoCapacity(1, 0).value() == 0);
    near(value(core.ammoConsumption(1, 2.0, false)), 2.0);
    const auto empty = core.grappleUse(1, 0, true, true);
    assert(empty);
    assert(empty->mayUse == (phase == dp::WorldPhase::Night));
    assert(empty->shouldWaitForRecharge == (phase != dp::WorldPhase::Night));
    assert(!empty->shouldConsumeStoredUse);
    const auto ready = core.grappleUse(1, 3, true, true);
    assert(ready->mayUse);
    assert(ready->shouldConsumeStoredUse == (phase != dp::WorldPhase::Night));
    assert(!core.grappleUse(1, 3, false, true)->mayUse);
    assert(!core.grappleUse(1, 3, true, false)->mayUse);
  }
}

void testHealingAndLifecycle() {
  dp::PolicyCore core;
  const auto original = originalBaseline();
  assert(core.rebuild(1, original));
  assert(core.observe(frame(1, 0.0, dp::WorldPhase::Day)) == dp::ObserveStatus::Active);
  assert(core.notifyDamage(1));
  near(value(core.regenerate(1, 50.0, 200.0)), 50.0);
  // 2.0s 等待窗口内不回血，期间再次受伤也不重置首次受击时间。
  assert(core.observe(frame(1, 0.8)) == dp::ObserveStatus::Active);
  assert(core.notifyDamage(1));
  near(value(core.regenerate(1, 40.0, 200.0)), 40.0);
  assert(core.observe(frame(1, 1.999)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 40.0, 200.0)), 40.0);
  assert(core.observe(frame(1, 2.0)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 40.0, 200.0)), 40.0);
  // 满 2.0s 后立即按 20%/秒（200 血 = 40 点/秒）持续恢复。
  assert(core.observe(frame(1, 2.5)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 40.0, 200.0)), 60.0);
  near(value(core.regenerate(1, 60.0, 200.0)), 60.0);
  assert(core.observe(frame(1, 3.5)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 60.0, 200.0)), 100.0);
  // 回血过程中再次受伤不重置等待、不中断恢复。
  assert(core.notifyDamage(1));
  near(value(core.regenerate(1, 60.0, 200.0)), 60.0);
  assert(core.observe(frame(1, 4.0)) == dp::ObserveStatus::Active);
  assert(core.notifyDamage(1));
  near(value(core.regenerate(1, 60.0, 200.0)), 80.0);
  assert(core.observe(frame(1, 4.25)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 80.0, 200.0)), 90.0);
  assert(core.observe(frame(1, 100.0)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 65.0, 200.0)), 200.0);
  // 回满 100% 后再次受伤，应重新开始 2.0s 等待。
  assert(core.notifyDamage(1));
  assert(core.observe(frame(1, 101.5)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 150.0, 200.0)), 150.0);
  assert(core.observe(frame(1, 102.25)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(1, 150.0, 200.0)), 160.0);
  near(value(core.regenerate(1, 0.0, 200.0)), 0.0);

  assert(core.observe(frame(1,103.0,dp::WorldPhase::Night))==dp::ObserveStatus::Active);
  near(value(core.regenerate(1,20.0,200.0)),200.0);
  assert(core.notifyDamage(1));near(value(core.regenerate(1,1.0,200.0)),200.0);
  near(value(core.regenerate(1,200.0,150.0)),150.0);
  near(value(core.regenerate(1,150.0,250.0)),250.0);
  near(value(core.regenerate(1,0.0,250.0)),0.0);
  assert(core.observe(frame(1,103.1,dp::WorldPhase::Day))==dp::ObserveStatus::Active);
  assert(core.notifyDamage(1));
  near(value(core.regenerate(1,50.0,200.0)),50.0);
  assert(core.observe(frame(1,105.2,dp::WorldPhase::Day))==dp::ObserveStatus::Active);
  near(value(core.regenerate(1,50.0,200.0)),54.0);

  auto paused = frame(1, 106.0, dp::WorldPhase::Night);
  paused.isPaused = true;
  assert(core.observe(paused) == dp::ObserveStatus::Suspended);
  assert(!core.effective(1));
  assert(!core.regenerate(1, 50.0, 200.0));
  assert(!core.notifyDamage(1));
  assert(core.baseline(1));
  assert(core.phase() == dp::WorldPhase::Unknown);
  assert(core.observe(frame(1, 107.0)) == dp::ObserveStatus::NewGenerationRequired);
  assert(core.rebuild(2, original));
  assert(core.observe(frame(2, 0.0)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(2, 50.0, 200.0)), 50.0);
  assert(core.observe(frame(2, 2.5)) == dp::ObserveStatus::Active);
  near(value(core.regenerate(2, 50.0, 200.0)), 70.0);
  auto dead = frame(2, 3.0);
  dead.isAlive = false;
  assert(core.observe(dead) == dp::ObserveStatus::Suspended);
  assert(!core.damage(2, dp::DamageSource::NormalFall, 100.0));
  assert(core.observe(frame(2, 4.0)) == dp::ObserveStatus::NewGenerationRequired);
  assert(core.rebuild(3, original));
  assert(core.observe(frame(3, 10.0)) == dp::ObserveStatus::Active);
  assert(core.observe(frame(3, 9.0)) == dp::ObserveStatus::InvalidTime);
  assert(core.observe(frame(3, 11.0)) == dp::ObserveStatus::NewGenerationRequired);
  assert(core.rebuild(4, original));
  assert(core.observe(frame(4, 0.0)) == dp::ObserveStatus::Active);
  assert(core.notifyDamage(4));
  near(value(core.regenerate(4, 100.0, 200.0)), 100.0);
  // 前 2.0s 连续挨打不回血也不重置计时，满 2.0s 后连续挨打持续按 20%/秒（+2.0/tick）回血。
  double hp = 100.0;
  for (int tick = 1; tick <= 40; ++tick) {
    assert(core.observe(frame(4, tick * 0.05)) == dp::ObserveStatus::Active);
    hp -= 0.5;
    assert(core.notifyDamage(4));
    const double after = value(core.regenerate(4, hp, 200.0));
    near(after, hp);
    hp = after;
  }
  near(hp, 80.0);
  for (int tick = 41; tick <= 60; ++tick) {
    assert(core.observe(frame(4, tick * 0.05)) == dp::ObserveStatus::Active);
    hp -= 0.5;
    assert(core.notifyDamage(4));
    const double after = value(core.regenerate(4, hp, 200.0));
    near(after, hp + 2.0);
    near(value(core.regenerate(4, after, 200.0)), after);
    hp = after;
  }
  near(hp, 110.0); // 40 healing minus 10 actual damage over the third second.
}

void testInvalidValues() {
  const auto original = originalBaseline();
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double infinity = std::numeric_limits<double>::infinity();
  const double maximum = std::numeric_limits<double>::max();
  for (double invalid : {-1.0, nan, infinity, maximum}) {
    auto broken = original;
    broken.grapple.rangeMeters = invalid;
    assert(!dp::evaluate(broken, dp::WorldPhase::Day));
  }
  // UV照射参数已恢复1倍，最大有限原值应保留；仍增强的普通灯继续验证溢出门槛。
  auto uvOriginalMaximum = original;
  uvOriginalMaximum.uv.brightness = maximum;
  uvOriginalMaximum.uv.rangeMeters = maximum;
  uvOriginalMaximum.uv.beamRange = maximum;
  const auto uvPreserved = dp::evaluate(uvOriginalMaximum, dp::WorldPhase::Night);
  assert(uvPreserved && uvPreserved->uv.brightness == maximum &&
         uvPreserved->uv.rangeMeters == maximum && uvPreserved->uv.beamRange == maximum);
  auto nightOverflow = original;
  nightOverflow.flashlight.brightness = maximum;
  assert(dp::evaluate(nightOverflow, dp::WorldPhase::Unknown));
  assert(!dp::evaluate(nightOverflow, dp::WorldPhase::Day));
  assert(!dp::evaluate(nightOverflow, dp::WorldPhase::Night));
  dp::PolicyCore core;
  assert(core.rebuild(1, original));
  assert(!core.rebuild(2, nightOverflow));
  assert(core.generation() == 2);
  assert(!core.baseline(2));
  assert(core.observe(frame(2, 0.0)) == dp::ObserveStatus::NoBaseline);
  assert(core.bindBaseline(2, original));
  assert(core.observe(frame(2, 0.0)) == dp::ObserveStatus::Active);
  for (double invalid : {-1.0, nan, infinity}) {
    assert(!core.staminaCost(2, dp::StaminaAction::Run, invalid));
    assert(!core.damage(2, dp::DamageSource::NormalFall, invalid));
    assert(!core.durabilityLoss(2, invalid));
    assert(!core.ammoConsumption(2, invalid, true));
    assert(!core.craftDuration(2, invalid, true));
    assert(!core.regenerate(2, invalid, 100.0));
    assert(!core.regenerate(2, 20.0, invalid));
  }
  assert(!core.regenerate(2, 101.0, 100.0));
  assert(!core.regenerate(2, 20.0, 0.0));
  assert(!core.attackDamage(2, dp::AttackKind::Kick, maximum));
  assert(!core.staminaCost(2, static_cast<dp::StaminaAction>(999), 1.0));
  assert(!core.attackDamage(2, static_cast<dp::AttackKind>(999), 1.0));
  assert(!core.damage(2, static_cast<dp::DamageSource>(999), 1.0));
  assert(!core.searchDuration(2, static_cast<dp::InteractionKind>(999), 1.0));
  assert(!dp::evaluate(original, static_cast<dp::WorldPhase>(999)));
  const auto limit = std::numeric_limits<std::uint64_t>::max();
  assert(core.ammoCapacity(2, limit / 5).value() == (limit / 5) * 5);
  assert(!core.ammoCapacity(2, limit / 5 + 1));
  assert(!core.inventoryCapacity(2, limit / 3 + 1));
  for (double invalid : {-1.0, nan, infinity, maximum}) assert(!dp::isValidGameTime(invalid));
  assert(core.observe(frame(2, nan)) == dp::ObserveStatus::InvalidTime);
  assert(!core.effective(2));
  assert(core.rebuild(3, original));
  assert(core.observe(frame(3, 0.0, static_cast<dp::WorldPhase>(999))) == dp::ObserveStatus::InvalidPhase);
}

}  // namespace

int main() {
  testFixedProfilesAndCycles();
  testAllActionRules();
  testHealingAndLifecycle();
  testInvalidValues();
  std::cout << "policy_tests: assertions completed\n";
  return 0;
}

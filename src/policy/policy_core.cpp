#include "policy_core.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dying_light::policy {
namespace {

bool isNonNegative(double value) noexcept {
  return std::isfinite(value) && value >= 0.0;
}

std::optional<double> multiply(double value, double factor) noexcept {
  if (!isNonNegative(value)) return std::nullopt;
  const double result = value * factor;
  if (!isNonNegative(result)) return std::nullopt;
  return result;
}

bool isValidBaseline(const Baseline& baseline) noexcept {
  const double values[] = {
    baseline.grapple.rangeMeters, baseline.grapple.rechargeUsesPerSecond,
    baseline.grapple.cooldownSeconds, baseline.grapple.staminaCost,
    baseline.uv.durationSeconds, baseline.uv.drainPerSecond,
    baseline.uv.rechargePerSecond, baseline.uv.recoveryPerSecond,
    baseline.uv.brightness, baseline.uv.rangeMeters, baseline.uv.beamRange,
    baseline.uv.volatileSuppression, baseline.flashlight.brightness,
    baseline.flashlight.rangeMeters, baseline.flashlight.beamRange
  };
  for (double value : values) {
    if (!isNonNegative(value)) return false;
  }
  return true;
}

bool isKick(AttackKind kind) noexcept {
  return kind == AttackKind::Kick || kind == AttackKind::Dropkick ||
         kind == AttackKind::GrappleKick;
}

bool isValidAttack(AttackKind kind) noexcept {
  return isKick(kind) || kind == AttackKind::OrdinaryWeapon || kind == AttackKind::Other;
}

}  // namespace

bool isValidWorldPhase(WorldPhase phase) noexcept {
  return phase == WorldPhase::Unknown || phase == WorldPhase::Day ||
         phase == WorldPhase::Night;
}

bool isValidGameTime(double seconds) noexcept {
  // 保证最短的固定调度间隔仍可表达，排除 NaN/Inf 和失去时间分辨率的值。
  return isNonNegative(seconds) && std::isfinite(seconds + 1.0) &&
         seconds + 0.25 > seconds;
}

std::optional<EffectiveProfile> evaluate(const Baseline& baseline,
                                         WorldPhase phase) noexcept {
  if (!isValidWorldPhase(phase) || !isValidBaseline(baseline)) return std::nullopt;
  EffectiveProfile result;
  result.observedPhase = phase;
  result.isNight = phase == WorldPhase::Night;
  result.grapple.storedUses = FixedRules::grappleStoredUses;
  const auto range = multiply(baseline.grapple.rangeMeters,
                              FixedRules::grappleRangeMultiplier);
  const auto recharge = multiply(baseline.grapple.rechargeUsesPerSecond,
                                 FixedRules::grappleRechargeMultiplier);
  if (!range || !recharge) return std::nullopt;
  result.grapple.rangeMeters = *range;
  result.grapple.rechargeUsesPerSecond = *recharge;
  result.grapple.cooldownSeconds = 0.0;
  result.grapple.staminaCost = 0.0;
  result.grapple.hasUnlimitedUses = result.isNight;
  result.grapple.shouldSkipRechargeWait = result.isNight;
  result.uv = baseline.uv;
  result.flashlight = baseline.flashlight;

  if (phase == WorldPhase::Day || phase == WorldPhase::Night) {
    struct FieldScale { double* destination; double factor; };
    const FieldScale flashlightFields[] = {
      {&result.flashlight.brightness, FixedRules::nightLightBrightnessMultiplier},
      {&result.flashlight.rangeMeters, FixedRules::nightLightRangeMultiplier},
      {&result.flashlight.beamRange, FixedRules::nightLightBeamMultiplier}
    };
    for (const auto& field : flashlightFields) {
      const auto value = multiply(*field.destination, field.factor);
      if (!value) return std::nullopt;
      *field.destination = *value;
    }
  }

  if (result.isNight) {
    struct FieldScale { double* destination; double factor; };
    const FieldScale fields[] = {
      {&result.uv.durationSeconds, FixedRules::nightUvDurationMultiplier},
      {&result.uv.drainPerSecond, FixedRules::nightUvDrainMultiplier},
      {&result.uv.rechargePerSecond, FixedRules::nightUvRechargeMultiplier},
      {&result.uv.recoveryPerSecond, FixedRules::nightUvRecoveryMultiplier},
      {&result.uv.brightness, FixedRules::nightUvBrightnessMultiplier},
      {&result.uv.rangeMeters, FixedRules::nightUvRangeMultiplier},
      {&result.uv.beamRange, FixedRules::nightUvBeamMultiplier},
      {&result.uv.volatileSuppression, FixedRules::nightUvSuppressionMultiplier}
    };
    for (const auto& field : fields) {
      const auto value = multiply(*field.destination, field.factor);
      if (!value) return std::nullopt;
      *field.destination = *value;
    }
  }
  return result;
}

bool PolicyCore::reset(Generation generation) noexcept {
  if (generation == 0 || generation <= generation_) return false;
  generation_ = generation;
  baseline_.reset();
  phase_ = WorldPhase::Unknown;
  isActive_ = false;
  needsNewGeneration_ = false;
  gameSeconds_ = 0.0;
  lastObservedTime_.reset();
  lastDamageTime_.reset();
  lastHealingTime_.reset();
  return true;
}

bool PolicyCore::bindBaseline(Generation generation, const Baseline& baseline) noexcept {
  if (generation == 0 || generation != generation_ || baseline_ || needsNewGeneration_) {
    return false;
  }
  // 两种模式均先验证；夜间溢出不会留下一组部分生效的字段。
  if (!evaluate(baseline, WorldPhase::Day) || !evaluate(baseline, WorldPhase::Night)) {
    return false;
  }
  baseline_ = baseline;
  return true;
}

bool PolicyCore::rebuild(Generation generation, const Baseline& baseline) noexcept {
  if (!reset(generation)) return false;
  return bindBaseline(generation, baseline);
}

void PolicyCore::suspend() noexcept {
  isActive_ = false;
  needsNewGeneration_ = true;
  phase_ = WorldPhase::Unknown;
  lastObservedTime_.reset();
  lastDamageTime_.reset();
  lastHealingTime_.reset();
}

ObserveStatus PolicyCore::observe(const SessionFrame& frame) noexcept {
  if (frame.generation == 0 || frame.generation != generation_) {
    return ObserveStatus::StaleGeneration;
  }
  if (!isValidGameTime(frame.gameSeconds)) {
    suspend();
    return ObserveStatus::InvalidTime;
  }
  if (!isValidWorldPhase(frame.phase)) {
    suspend();
    return ObserveStatus::InvalidPhase;
  }
  if (!frame.isAlive || frame.isPaused) {
    suspend();
    return ObserveStatus::Suspended;
  }
  if (needsNewGeneration_) return ObserveStatus::NewGenerationRequired;
  if (!baseline_) return ObserveStatus::NoBaseline;
  if (lastObservedTime_ && frame.gameSeconds < *lastObservedTime_) {
    suspend();
    return ObserveStatus::InvalidTime;
  }
  if (!isActive_) {
    lastDamageTime_ = frame.gameSeconds;
    lastHealingTime_ = frame.gameSeconds;
  }
  isActive_ = true;
  phase_ = frame.phase;
  gameSeconds_ = frame.gameSeconds;
  lastObservedTime_ = frame.gameSeconds;
  return ObserveStatus::Active;
}

bool PolicyCore::isActive(Generation generation) const noexcept {
  return generation != 0 && generation == generation_ && isActive_ && baseline_ &&
         !needsNewGeneration_;
}

std::optional<EffectiveProfile> PolicyCore::effective(Generation generation) const noexcept {
  if (!isActive(generation)) return std::nullopt;
  return evaluate(*baseline_, phase_);
}

const Baseline* PolicyCore::baseline(Generation generation) const noexcept {
  if (generation == 0 || generation != generation_ || !baseline_) return nullptr;
  return &*baseline_;
}

bool PolicyCore::notifyDamage(Generation generation) noexcept {
  if (!isActive(generation)) return false;
  // 连续受伤不重置首次受击时间戳，也不中断已经开始的持续回血。
  if (!lastDamageTime_) lastDamageTime_ = gameSeconds_;
  return true;
}

std::optional<double> PolicyCore::regenerate(Generation generation, double currentHp,
                                            double maximumHp) noexcept {
  if (!isActive(generation) || !isNonNegative(currentHp) ||
      !std::isfinite(maximumHp) || maximumHp <= 0.0 ||
      (currentHp > maximumHp && phase_ != WorldPhase::Night)) {
    return std::nullopt;
  }
  const double previous = lastHealingTime_.value_or(gameSeconds_);
  lastHealingTime_ = gameSeconds_;
  if (currentHp == 0.0) {
    // 即使绑定层尚未发出死亡事件，也不把零生命值恢复成存活。
    lastDamageTime_.reset();
    return 0.0;
  }
  if (FixedRules::nightFullHealth && phase_ == WorldPhase::Night) {
    lastDamageTime_.reset();
    return maximumHp;
  }
  if (currentHp == maximumHp) {
    lastDamageTime_.reset();
    return currentHp;
  }
  if (!lastDamageTime_) lastDamageTime_ = previous;
  const double start = FixedRules::healingDelaySeconds == 0.0 ? previous :
      *lastDamageTime_ + FixedRules::healingDelaySeconds;
  const double elapsed = std::max(0.0, gameSeconds_ - std::max(previous, start));
  if (elapsed == 0.0) return currentHp;
  const double rate = maximumHp * FixedRules::healingMaxHpPerSecond;
  const double missing = maximumHp - currentHp;
  // 先比较补满所需时间，避免 rate * 大时间间隔溢出。
  if (rate == 0.0) return currentHp;
  if (elapsed >= missing / rate) {
    lastDamageTime_.reset();
    return maximumHp;
  }
  return std::min(maximumHp, currentHp + rate * elapsed);
}

std::optional<double> PolicyCore::scale(Generation generation, double original,
                                       double multiplier) const noexcept {
  if (!isActive(generation)) return std::nullopt;
  return multiply(original, multiplier);
}

std::optional<std::uint64_t> PolicyCore::scaleCapacity(Generation generation,
                                                      std::uint64_t original,
                                                      std::uint64_t multiplier) const noexcept {
  if (!isActive(generation) || original > std::numeric_limits<std::uint64_t>::max() /
                                         multiplier) return std::nullopt;
  return original * multiplier;
}

std::optional<double> PolicyCore::staminaCost(Generation generation, StaminaAction action,
                                             double originalCost) const noexcept {
  switch (action) {
    case StaminaAction::Run:
    case StaminaAction::Jump:
    case StaminaAction::Dropkick:
    case StaminaAction::GrappleKick:
    case StaminaAction::Slide:
    case StaminaAction::JumpAttack:
    case StaminaAction::ShieldAttack:
    case StaminaAction::OtherParkour:
    case StaminaAction::Grapple:
      return scale(generation, originalCost, 0.0);
    case StaminaAction::OrdinaryWeaponSwing:
      return scale(generation, originalCost, phase_ == WorldPhase::Night ? 0.0 : 1.0);
    case StaminaAction::Other:
      return scale(generation, originalCost, 1.0);
  }
  return std::nullopt;
}

std::optional<double> PolicyCore::attackDamage(Generation generation, AttackKind kind,
                                              double originalDamage) const noexcept {
  if (!isValidAttack(kind)) return std::nullopt;
  return scale(generation, originalDamage, isKick(kind) ? FixedRules::kickDamageMultiplier : 1.0);
}

std::optional<double> PolicyCore::knockback(Generation generation, AttackKind kind,
                                           double originalStrength,
                                           bool nativeTargetAllowsKnockback) const noexcept {
  if (!isValidAttack(kind)) return std::nullopt;
  const bool enhanced = phase_ == WorldPhase::Night && isKick(kind) &&
                        nativeTargetAllowsKnockback;
  return scale(generation, originalStrength,
               enhanced ? FixedRules::nightKickKnockbackMultiplier : 1.0);
}

std::optional<double> PolicyCore::damage(Generation generation, DamageSource source,
                                        double originalDamage) const noexcept {
  switch (source) {
    case DamageSource::NormalFall:
      return scale(generation, originalDamage, 0.0);
    case DamageSource::OutOfBounds:
    case DamageSource::StoryDeath:
    case DamageSource::ForcedDeathZone:
    case DamageSource::Explosion:
    case DamageSource::Fire:
    case DamageSource::Poison:
    case DamageSource::EnemyAttack:
    case DamageSource::Suffocation:
    case DamageSource::Other:
      return scale(generation, originalDamage, 1.0);
  }
  return std::nullopt;
}

std::optional<double> PolicyCore::searchDuration(Generation generation, InteractionKind kind,
                                                double originalSeconds) const noexcept {
  switch (kind) {
    case InteractionKind::OrdinaryContainer:
    case InteractionKind::OrdinaryCorpse:
    case InteractionKind::OrdinarySupplyPoint:
      return scale(generation, originalSeconds, FixedRules::normalSearchTimeMultiplier);
    case InteractionKind::Lockpicking:
    case InteractionKind::Quest:
    case InteractionKind::Story:
    case InteractionKind::Mechanism:
    case InteractionKind::Other:
      return scale(generation, originalSeconds, 1.0);
  }
  return std::nullopt;
}

std::optional<double> PolicyCore::craftDuration(Generation generation, double originalSeconds,
                                               bool nativeRequirementsMet) const noexcept {
  return scale(generation, originalSeconds, nativeRequirementsMet ? 0.0 : 1.0);
}

std::optional<std::uint64_t> PolicyCore::ammoCapacity(Generation generation,
                                                    std::uint64_t originalCapacity) const noexcept {
  return scaleCapacity(generation, originalCapacity, FixedRules::ammoCapacityMultiplier);
}

std::optional<std::uint64_t> PolicyCore::inventoryCapacity(Generation generation,
                                                         std::uint64_t originalCapacity) const noexcept {
  return scaleCapacity(generation, originalCapacity, FixedRules::inventoryCapacityMultiplier);
}

std::optional<double> PolicyCore::ammoConsumption(Generation generation, double originalAmount,
                                                 bool managedByAmmoInventory) const noexcept {
  const bool infinite = phase_ == WorldPhase::Night && managedByAmmoInventory;
  return scale(generation, originalAmount, infinite ? 0.0 : 1.0);
}

std::optional<double> PolicyCore::durabilityLoss(Generation generation,
                                               double originalLoss) const noexcept {
  return scale(generation, originalLoss, phase_ == WorldPhase::Night ?
               FixedRules::nightDurabilityLossMultiplier : 1.0);
}

std::optional<GrappleUseDecision> PolicyCore::grappleUse(Generation generation,
                                                        std::uint32_t storedUses,
                                                        bool nativeTargetIsValid,
                                                        bool nativeCollisionAllowsUse) const noexcept {
  if (!isActive(generation)) return std::nullopt;
  const bool allowedTarget = nativeTargetIsValid && nativeCollisionAllowsUse;
  const bool infinite = phase_ == WorldPhase::Night;
  GrappleUseDecision result;
  result.mayUse = allowedTarget && (infinite || storedUses > 0);
  result.shouldConsumeStoredUse = result.mayUse && !infinite;
  result.shouldWaitForRecharge = allowedTarget && !infinite && storedUses == 0;
  return result;
}

}  // namespace dying_light::policy

#pragma once

#include <cstdint>
#include <optional>

namespace dying_light::policy {

using Generation = std::uint64_t;

enum class WorldPhase { Unknown, Day, Night };

// 时间来自游戏单调时钟；读档、切图、重生、睡觉和暂停恢复须换代。
struct SessionFrame {
  Generation generation = 0;
  WorldPhase phase = WorldPhase::Unknown;
  double gameSeconds = 0.0;
  bool isAlive = false;
  bool isPaused = true;
};

struct GrappleBaseline {
  double rangeMeters = 0.0;
  double rechargeUsesPerSecond = 0.0;
  double cooldownSeconds = 0.0;
  double staminaCost = 0.0;
};

struct UvParameters {
  // 续航结果语义，不是电量上限；与降低消耗率按同一效果映射，避免九倍叠加。
  double durationSeconds = 0.0;
  double drainPerSecond = 0.0;
  double rechargePerSecond = 0.0;
  double recoveryPerSecond = 0.0;
  double brightness = 0.0;
  double rangeMeters = 0.0;
  double beamRange = 0.0;
  double volatileSuppression = 0.0;
};

struct FlashlightParameters {
  double brightness = 0.0;
  double rangeMeters = 0.0;
  double beamRange = 0.0;
};

// 只接收未修改的原版值，不接收 EffectiveProfile；单位由绑定层确认。
struct Baseline {
  GrappleBaseline grapple;
  UvParameters uv;
  FlashlightParameters flashlight;
};

struct GrappleParameters {
  std::uint32_t storedUses = 3;
  double rangeMeters = 0.0;
  double rechargeUsesPerSecond = 0.0;
  double cooldownSeconds = 0.0;
  double staminaCost = 0.0;
  bool hasUnlimitedUses = false;
  bool shouldSkipRechargeWait = false;
};

struct EffectiveProfile {
  WorldPhase observedPhase = WorldPhase::Unknown;
  bool isNight = false;
  GrappleParameters grapple;
  UvParameters uv;
  FlashlightParameters flashlight;
};

// 编译期规则，无菜单和运行时倍率设置。
struct FixedRules final {
  static constexpr std::uint32_t grappleStoredUses = 3;
  static constexpr double grappleRangeMultiplier = 3.0;
  static constexpr double grappleRechargeMultiplier = 3.0;
  static constexpr double healingDelaySeconds = 2.0;
  static constexpr double healingMaxHpPerSecond = 0.20;
  static constexpr std::uint64_t ammoCapacityMultiplier = 5;
  static constexpr std::uint64_t inventoryCapacityMultiplier = 3;
  static constexpr double kickDamageMultiplier = 5.0;
  static constexpr double normalSearchTimeMultiplier = 1.0 / 3.0;
  static constexpr double nightDurabilityLossMultiplier = 0.0;
  static constexpr bool nightFullHealth = true;
  static constexpr float nightMovementMultiplier = 1.5f;
  // 最新方案正式取消击退增强，日夜保持原版物理量。
  static constexpr double nightKickKnockbackMultiplier = 1.0;
  static constexpr double nightUvDurationMultiplier = 3.0;
  static constexpr double nightUvDrainMultiplier = 1.0 / 3.0;
  static constexpr double nightUvRechargeMultiplier = 3.0;
  static constexpr double nightUvRecoveryMultiplier = 3.0;
  // 最新确认方案：UV视觉与照射几何保持原版，仅保持续航、充能与压制增强。
  static constexpr double nightUvBrightnessMultiplier = 1.0;
  static constexpr double nightUvRangeMultiplier = 1.0;
  static constexpr double nightUvBeamMultiplier = 1.0;
  static constexpr double nightUvSuppressionMultiplier = 1.25;
  static constexpr double nightLightBrightnessMultiplier = 1.5;
  static constexpr double nightLightRangeMultiplier = 1.5;
  static constexpr double nightLightBeamMultiplier = 1.25;
};

bool isValidWorldPhase(WorldPhase phase) noexcept;
bool isValidGameTime(double seconds) noexcept;
std::optional<EffectiveProfile> evaluate(const Baseline& baseline,
                                         WorldPhase phase) noexcept;

enum class StaminaAction {
  Run, Jump, Dropkick, GrappleKick, Slide, JumpAttack, ShieldAttack,
  OtherParkour, Grapple, OrdinaryWeaponSwing, Other
};
enum class AttackKind { Kick, Dropkick, GrappleKick, OrdinaryWeapon, Other };
enum class DamageSource {
  NormalFall, OutOfBounds, StoryDeath, ForcedDeathZone, Explosion,
  Fire, Poison, EnemyAttack, Suffocation, Other
};
enum class InteractionKind {
  OrdinaryContainer, OrdinaryCorpse, OrdinarySupplyPoint,
  Lockpicking, Quest, Story, Mechanism, Other
};
enum class ObserveStatus {
  Active, Suspended, NoBaseline, StaleGeneration,
  NewGenerationRequired, InvalidTime, InvalidPhase
};

struct GrappleUseDecision {
  bool mayUse = false;
  bool shouldConsumeStoredUse = false;
  bool shouldWaitForRecharge = false;
};

// 单线程调用。核心只作决策，不写游戏对象，不伪造 SDK/句柄/布局。
class PolicyCore final {
 public:
  bool reset(Generation generation) noexcept;
  bool bindBaseline(Generation generation, const Baseline& baseline) noexcept;
  bool rebuild(Generation generation, const Baseline& baseline) noexcept;
  ObserveStatus observe(const SessionFrame& frame) noexcept;

  Generation generation() const noexcept { return generation_; }
  bool isActive(Generation generation) const noexcept;
  WorldPhase phase() const noexcept { return phase_; }
  double gameSeconds() const noexcept { return gameSeconds_; }
  std::optional<EffectiveProfile> effective(Generation generation) const noexcept;
  // 指针只在本代有效；绑定层恢复原版值后再 reset/rebuild。
  const Baseline* baseline(Generation generation) const noexcept;

  bool notifyDamage(Generation generation) noexcept;
  // observe -> 原生受伤事件 notifyDamage -> regenerate；同时间重复调用不累计。
  std::optional<double> regenerate(Generation generation, double currentHp,
                                   double maximumHp) noexcept;

  std::optional<double> staminaCost(Generation generation, StaminaAction action,
                                    double originalCost) const noexcept;
  std::optional<double> attackDamage(Generation generation, AttackKind kind,
                                     double originalDamage) const noexcept;
  std::optional<double> knockback(Generation generation, AttackKind kind,
                                  double originalStrength,
                                  bool nativeTargetAllowsKnockback) const noexcept;
  std::optional<double> damage(Generation generation, DamageSource source,
                               double originalDamage) const noexcept;
  std::optional<double> searchDuration(Generation generation, InteractionKind kind,
                                       double originalSeconds) const noexcept;
  std::optional<double> craftDuration(Generation generation, double originalSeconds,
                                      bool nativeRequirementsMet) const noexcept;
  // 所有库存系统弹药类型共用；不改弹匣、射速、换弹或武器伤害。
  std::optional<std::uint64_t> ammoCapacity(Generation generation,
                                           std::uint64_t originalCapacity) const noexcept;
  std::optional<std::uint64_t> inventoryCapacity(Generation generation,
                                                std::uint64_t originalCapacity) const noexcept;
  std::optional<double> ammoConsumption(Generation generation, double originalAmount,
                                        bool managedByAmmoInventory) const noexcept;
  std::optional<double> durabilityLoss(Generation generation,
                                       double originalLoss) const noexcept;
  std::optional<GrappleUseDecision> grappleUse(Generation generation,
                                               std::uint32_t storedUses,
                                               bool nativeTargetIsValid,
                                               bool nativeCollisionAllowsUse) const noexcept;

 private:
  void suspend() noexcept;
  std::optional<double> scale(Generation generation, double original,
                              double multiplier) const noexcept;
  std::optional<std::uint64_t> scaleCapacity(Generation generation,
                                             std::uint64_t original,
                                             std::uint64_t multiplier) const noexcept;

  Generation generation_ = 0;
  std::optional<Baseline> baseline_;
  WorldPhase phase_ = WorldPhase::Unknown;
  bool isActive_ = false;
  bool needsNewGeneration_ = false;
  double gameSeconds_ = 0.0;
  std::optional<double> lastObservedTime_;
  std::optional<double> lastDamageTime_;
  std::optional<double> lastHealingTime_;
};

}  // namespace dying_light::policy

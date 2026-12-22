#pragma once
#include <cstddef>
#include <cstdint>

// Authoritative pinned binary layout for Steam Dying Light 1.55 x64.
// Every hook RVA, vtable pointer, and field offset below is statically verified
// against the pinned game/engine DLL SHA-256 identities and rechecked at runtime
// before installing hooks.
namespace dying_light::runtime::addresses {

// ---------------------------------------------------------------------------
// Module SHA-256 identities (Steam Dying Light 1.55 x64)
// ---------------------------------------------------------------------------
inline constexpr char kGameDllSha256[] =
    "59f4399ca570ca490607d6873bff6678d8e4d65054987ec74a726200a36a39aa";
inline constexpr char kEngineDllSha256[] =
    "4e4fb486758ffeffa8970d8b1cce9216bcb9b0a7026f6ef844ebd4fa753c2633";

// ---------------------------------------------------------------------------
// engine_x64_rwdi.dll RVAs
// ---------------------------------------------------------------------------
namespace engine {
inline constexpr std::uintptr_t kAnimPlayRva        = 0x0d8940;
inline constexpr std::uintptr_t kPositionRva        = 0x13c920;
inline constexpr std::uintptr_t kGetAnimBindRva     = 0x1493f0;
inline constexpr std::uintptr_t kGetLevelRva        = 0x2521d0;
inline constexpr std::uintptr_t kNetIdRva           = 0x2538c0;
inline constexpr std::uintptr_t kFindRadiusRva      = 0x299560;
inline constexpr std::uintptr_t kFindEntityRva      = 0x29d480;
inline constexpr std::uintptr_t kCrtFreeImportRva   = 0x7e4f38;
inline constexpr std::uintptr_t kAnimVptrRva        = 0x826440;
}  // namespace engine

// ---------------------------------------------------------------------------
// gamedll_x64_rwdi.dll RVAs and verified struct offsets
// ---------------------------------------------------------------------------
namespace game {

// World / day-night clock
namespace world {
inline constexpr std::uintptr_t kIsNightRva         = 0x3fd340;
inline constexpr std::uintptr_t kGlobalPointerRva   = 0x1c11bd0;
inline constexpr std::uintptr_t kExpectedVtableRva  = 0x149f0a0;
inline constexpr std::uintptr_t kPhaseOffset        = 0x90;
}  // namespace world

// Local player, inventory, shared getters
namespace player {
inline constexpr std::uintptr_t kOwnerGetterRva       = 0x144470;
inline constexpr std::uintptr_t kPositionRva          = 0x191c60;
inline constexpr std::uintptr_t kLocalPlayerGetterRva = 0x365310;
inline constexpr std::uintptr_t kPresetGetterRva      = 0x429480;
inline constexpr std::uintptr_t kHumanDeadRva         = 0x5e41c0;
inline constexpr std::uintptr_t kHumanDeadAltRva      = 0x5e43b0;
inline constexpr std::uintptr_t kPackedIdLookupRva    = 0x6f9e40;
inline constexpr std::uintptr_t kCurrentItemRva       = 0xbdd950;
inline constexpr std::uintptr_t kGetAnimImportRva     = 0x137ac38;
inline constexpr std::uintptr_t kCrtFreeImportRva     = 0x137a3d0;
inline constexpr std::uintptr_t kProxyVtableRva       = 0x1563750;
inline constexpr std::uintptr_t kVtableRva            = 0x1702c80;
inline constexpr std::uintptr_t kVtableAltRva         = 0x1713968;
inline constexpr std::uintptr_t kWalletVtableRva      = 0x1728458;
inline constexpr std::uintptr_t kInventoryVtableRva   = 0x1728668;
inline constexpr std::uintptr_t kMainWalletVtableRva  = 0x1728b70;
inline constexpr std::uintptr_t kLocalRootRva         = 0x1c16348;
inline constexpr std::uintptr_t kNameRootRva          = 0x1d01e68;

inline constexpr std::uintptr_t kHealthVariableOffset = 0x8f8;
inline constexpr std::uintptr_t kInventoryOffset      = 0x938;
inline constexpr std::uintptr_t kEquipmentOffset      = 0xc50;
inline constexpr std::uintptr_t kInteractionOffset    = 0xc68;
inline constexpr std::uintptr_t kInventoryWalletsOff  = 0x40;
inline constexpr std::uintptr_t kWalletRowsOffset     = 0x40;
inline constexpr std::uintptr_t kWalletRowCountOffset = 0x48;
}  // namespace player

// Core hooks (skills, movement, grapple rope, health lock/regen, durability, ammo/consumables)
namespace core {
inline constexpr std::uintptr_t kHealthMaximumRva       = 0xba7170;
inline constexpr std::uintptr_t kHealthSetRva           = 0xbae690;
inline constexpr std::uintptr_t kDurabilityOwnerRva     = 0xbb93a0;
inline constexpr std::uintptr_t kDurabilityReturnRva    = 0xbb945f;
inline constexpr std::uintptr_t kHealthUpdateRva        = 0xbc0bc0;
inline constexpr std::uintptr_t kHealthCapReturnRva     = 0xbc0c6c;
inline constexpr std::uintptr_t kHealthTimeReturnRva    = 0xbc0e1a;
inline constexpr std::uintptr_t kHealthTimeMulReturnRva = 0xbc0e52;
inline constexpr std::uintptr_t kSkillReaderRva         = 0xc58e40;
inline constexpr std::uintptr_t kAmmoConsumeRva         = 0xcd3c20;
inline constexpr std::uintptr_t kMainRemoveRva          = 0xcd4a70;
inline constexpr std::uintptr_t kAggregateRemoveRva     = 0xcd60f0;
inline constexpr std::uintptr_t kAggregateChildRetRva   = 0xcd6124;
inline constexpr std::uintptr_t kMovementCallerRetRva   = 0xd48691;
inline constexpr std::uintptr_t kMovementSelectorRva    = 0xd49080;
inline constexpr std::uintptr_t kMovementStrafeRetRva   = 0xd493de;
inline constexpr std::uintptr_t kMovementFwdBackRetRva  = 0xd49953;
inline constexpr std::uintptr_t kMovementSprintStoreRva = 0xd49bdd;
inline constexpr std::uintptr_t kRopeUpdateRva          = 0xd751c0;
inline constexpr std::uintptr_t kRopeTransitionRva      = 0xd7b380;
inline constexpr std::uintptr_t kRopeDebitRva           = 0xd7b56b;
inline constexpr std::uintptr_t kRopeRechargeReturnRva  = 0xd7ea65;
inline constexpr std::uintptr_t kRopeMaximumRva         = 0xd7ead0;
inline constexpr std::uintptr_t kAmmoReturnOneRva       = 0xd9c3aa;
inline constexpr std::uintptr_t kAmmoReturnTwoRva       = 0xda18d9;
inline constexpr std::uintptr_t kHealthVarVtableRva     = 0x1701d90;
inline constexpr std::uintptr_t kMovementVtableRva      = 0x172f000;
inline constexpr std::uintptr_t kRopeVtableRva          = 0x17310d8;
}  // namespace core

// Equipment / flashlight / UV flashlight hooks
namespace equipment {
inline constexpr std::uintptr_t kUpdateRva         = 0xd1cbc0;
inline constexpr std::uintptr_t kRefreshCallerRva  = 0xd1d271;
inline constexpr std::uintptr_t kRefreshReturnRva  = 0xd1d276;
inline constexpr std::uintptr_t kRefreshRva        = 0xd1f980;
inline constexpr std::uintptr_t kRawDescVptrRva    = 0x1555fe0;
inline constexpr std::uintptr_t kControllerVptrRva = 0x172ce30;
}  // namespace equipment

// Instant craft hooks
namespace craft {
inline constexpr std::uintptr_t kCallerRva           = 0x849cfe;
inline constexpr std::uintptr_t kReturnRva           = 0x849d03;
inline constexpr std::uintptr_t kProgressAddressRva  = 0x849ce5;
inline constexpr std::uintptr_t kBeginRva            = 0x84fbb0;
inline constexpr std::uintptr_t kCountdownStoreRva   = 0x84fbf2;
inline constexpr std::uintptr_t kUpdateRva           = 0x850050;
inline constexpr std::uintptr_t kMenuVptrRva         = 0x15c1430;
inline constexpr std::uintptr_t kProgressOffset      = 0x760;
inline constexpr std::uintptr_t kCountdownOffset     = 0x3c;
}  // namespace craft

// Combat / UV suppression hooks
namespace combat {
inline constexpr std::uintptr_t kUvAcceptedRva         = 0x2d1e51;
inline constexpr std::uintptr_t kUvAcceptedContinueRva = 0x2d1e63;
inline constexpr std::uintptr_t kUvExpiryRva           = 0x2d35b0;
inline constexpr std::uintptr_t kPrimeIndexRva         = 0x2e65a0;
inline constexpr std::uintptr_t kVolatileIndexRva      = 0x2f4d80;
inline constexpr std::uintptr_t kVolatileHitRva        = 0x2f6da0;
inline constexpr std::uintptr_t kVolatileBaseCallRva   = 0x2f6fa5;
inline constexpr std::uintptr_t kUvIngressCallRva      = 0xac585e;
inline constexpr std::uintptr_t kUvIngressReturnRva    = 0xac5863;
inline constexpr std::uintptr_t kUvIngressRva          = 0xac5a50;
inline constexpr std::uintptr_t kLightParamsRva        = 0xd208d0;
inline constexpr std::uintptr_t kUvPacketVptrRva       = 0x1443f38;
inline constexpr std::uintptr_t kVolatileVptrRva       = 0x1469da8;
inline constexpr std::uintptr_t kDamagerVptrRva        = 0x1698dd0;
inline constexpr std::uintptr_t kUvHalfSecondRva       = 0x1926e04;
}  // namespace combat

// Night melee zero-stamina hooks
namespace stamina {
inline constexpr std::uintptr_t kGateContinueRva   = 0xdbb398;
inline constexpr std::uintptr_t kGateRejectRva     = 0xdbb3d0;
inline constexpr std::uintptr_t kInventoryItemVptr = 0x1540740;
inline constexpr std::uintptr_t kMeleeDescVptr     = 0x1559be0;
inline constexpr std::uintptr_t kStaminaVptr       = 0x172afa8;
inline constexpr std::uintptr_t kControllerVptr    = 0x1733ac0;
}  // namespace stamina

// Zombie / Volatile anti-chain-grab hooks
namespace volatile_grab {
inline constexpr std::uintptr_t kEligibilityRva     = 0xb9e180;
inline constexpr std::uintptr_t kCompareRva         = 0xd23212;
inline constexpr std::uintptr_t kCompareContinueRva = 0xd2321a;
inline constexpr std::uintptr_t kPairEntryRva       = 0xecca60;
inline constexpr std::uintptr_t kPrimeVptrRva       = 0x145feb0;
inline constexpr std::uintptr_t kVolatileVptrRva    = combat::kVolatileVptrRva;
}  // namespace volatile_grab

// Ordinary container / opening animation hooks (shared with pickup)
namespace containers {
inline constexpr std::uintptr_t kComplexActionRva      = 0xa6d6f0;
inline constexpr std::uintptr_t kActionRva             = 0xa784f0;
inline constexpr std::uintptr_t kStateRva              = 0xa78e60;
inline constexpr std::uintptr_t kOpenPlayReturnRva     = 0xa78f1b;
inline constexpr std::uintptr_t kVisualPlayCallRva     = 0xb3b9ba;
inline constexpr std::uintptr_t kVisualPlayReturnRva   = 0xb3b9c1;
inline constexpr std::uintptr_t kVisualRva             = 0xef4340;
inline constexpr std::uintptr_t kComplexVptrRva        = 0x165a950;
inline constexpr std::uintptr_t kComplexControlVptr    = 0x165afa8;
inline constexpr std::uintptr_t kComplexIgsVptr        = 0x165b248;
inline constexpr std::uintptr_t kComplexAreaVptrRva    = 0x165cfd8;
inline constexpr std::uintptr_t kComplexAreaControlVptr = 0x165d630;
inline constexpr std::uintptr_t kComplexAreaIgsVptr    = 0x165d8d0;
inline constexpr std::uintptr_t kContainerVptrRva      = 0x165e268;
inline constexpr std::uintptr_t kContainerControlVptr  = 0x165e8b0;
inline constexpr std::uintptr_t kContainerIgsVptr      = 0x165eb50;
}  // namespace containers

// Auto-pickup hooks
namespace pickup {
inline constexpr std::uintptr_t kConsumerRva                 = 0xb9b930;
inline constexpr std::uintptr_t kPlayerControllersCallRva    = 0xb9fb73;
inline constexpr std::uintptr_t kAddCoreRva                  = 0xbb9ec0;
inline constexpr std::uintptr_t kPlayerControllersUpdateRva  = 0xbd9390;
inline constexpr std::uintptr_t kPlayerControllersLoopRva    = 0xbd9547;
inline constexpr std::uintptr_t kContextBuilderRva           = 0xd2d7a0;
inline constexpr std::uintptr_t kConsumerReturnRva           = 0xd2d814;
inline constexpr std::uintptr_t kBulletDescVptrRva           = 0x154e0b8;
inline constexpr std::uintptr_t kCinematicCtrlVptrRva        = 0x172bb90;
inline constexpr std::uintptr_t kInteractionCtrlVptrRva      = 0x172db30;
inline constexpr std::uintptr_t kLockpickCtrlVptrRva         = 0x172e930;
}  // namespace pickup

}  // namespace game
}  // namespace dying_light::runtime::addresses

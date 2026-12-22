#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include "addresses.hpp"

namespace dying_light::runtime {
inline constexpr auto& supportedGameSha256 = addresses::kGameDllSha256;
inline constexpr auto& supportedEngineSha256 = addresses::kEngineDllSha256;
bool hashLoadedModuleFileHex(HMODULE module, char (&digest)[65]) noexcept;
inline bool hashLoadedModuleFile(HMODULE module, std::string& digest) noexcept {
  char hex[65]{};
  if (!hashLoadedModuleFileHex(module, hex)) {
    digest.clear();
    return false;
  }
  digest.assign(hex, 64);
  return true;
}
bool validateGameIdentity(HMODULE) noexcept;
bool validateEngineIdentity(HMODULE) noexcept;
bool validateOriginalInstructions(HMODULE) noexcept;
}

// Sandbox: tryb Płytka i tryb Pusta przestrzeń.

#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

#include "game/Level.h"

namespace game {

// Sandbox w dwóch trybach. Płytka, duża płytka 41 × 31 otworów bez limitów, ze złączem zasilania do
// wyboru; Pusta przestrzeń, bez stołu i bez terenu, części w zwykłej (czytelnej) skali, z przewodami.
enum class SandboxKind { Board, Empty };
enum class SandboxSupply { Dc12V, Ac9V };  // złącze płytki: zasilacz 12 V DC albo transformator 9 V AC

std::string_view sandboxLevelId(SandboxKind);         // „sandbox_board” / „sandbox”
std::string_view sandboxKindName(SandboxKind);        // „plytka” / „pusta” (zapis w interfejs.json; stare „stol” czytane jako pusta)
std::string_view sandboxSupplyName(SandboxSupply);    // „12v_dc” / „9v_ac”
std::string_view sandboxSupplyTypeId(SandboxSupply);  // typ części złącza: supply_12v_dc / transformer_9v_ac
std::optional<SandboxKind> sandboxKindFromName(std::string_view);
std::optional<SandboxSupply> sandboxSupplyFromName(std::string_view);

// Poziom sandboxa z assets/levels; na płytce złącze zasilania (część poziomu id 1) dostaje wybrany typ.
// Rzuca LoadError jak loadLevel.
Level loadSandbox(const std::filesystem::path& assets, SandboxKind, SandboxSupply);

}  // namespace game

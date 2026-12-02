// Budowa poziomów trybu Sandbox.

#include "game/Sandbox.h"

#include "game/LevelIo.h"

namespace game {

std::string_view sandboxLevelId(SandboxKind k) { return k == SandboxKind::Board ? "sandbox_board" : "sandbox"; }
std::string_view sandboxKindName(SandboxKind k) { return k == SandboxKind::Board ? "plytka" : "pusta"; }
std::string_view sandboxSupplyName(SandboxSupply s) { return s == SandboxSupply::Dc12V ? "12v_dc" : "9v_ac"; }
std::string_view sandboxSupplyTypeId(SandboxSupply s) {
  return s == SandboxSupply::Dc12V ? "supply_12v_dc" : "transformer_9v_ac";
}

std::optional<SandboxKind> sandboxKindFromName(std::string_view n) {
  for (SandboxKind k : {SandboxKind::Board, SandboxKind::Empty}) {
    if (n == sandboxKindName(k)) return k;
  }
  if (n == "stol") return SandboxKind::Empty;  // starszy zapis (dawny Stół warsztatowy)
  return std::nullopt;
}

std::optional<SandboxSupply> sandboxSupplyFromName(std::string_view n) {
  for (SandboxSupply s : {SandboxSupply::Dc12V, SandboxSupply::Ac9V}) {
    if (n == sandboxSupplyName(s)) return s;
  }
  return std::nullopt;
}

Level loadSandbox(const std::filesystem::path& assets, SandboxKind kind, SandboxSupply supply) {
  Level level = loadLevel(levelPath(assets, sandboxLevelId(kind)));
  if (kind == SandboxKind::Board) {
    for (PlacedPart& p : level.fixedParts) {
      if (p.type == "supply_12v_dc" || p.type == "transformer_9v_ac") p.type = std::string(sandboxSupplyTypeId(supply));
    }
  }
  return level;
}

}  // namespace game

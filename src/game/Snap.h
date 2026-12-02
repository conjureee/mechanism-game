// Przyciąganie: siatka, osie, zazębienia: czyste funkcje.

#pragma once

#include <vector>

#include "core/Vec2.h"
#include "game/Level.h"

namespace game {

// Przyciąganie przy stawianiu części. Czyste funkcje bez stanu.
enum class SnapKind { Grid, Coaxial, Mesh };
struct Snap {
  Vec2 pos;
  SnapKind kind = SnapKind::Grid;
  int targetId = -1;  // oś albo koło, do którego przyciągnięto
};

inline constexpr float kCoaxialSnapRadius = 0.04f;  // kursor bliżej istniejącej osi -> część na tej osi
inline constexpr float kMeshSnapBand = 0.05f;       // |odległość − (r₁ + r₂)| < 5 cm -> zazębienie
inline constexpr float kMeshSnapAngleDeg = 15.f;    // kierunek zazębienia co 15°

Vec2 snapToGrid(Vec2 world);  // siatka kGridStep

std::vector<const PlacedPart*> allParts(const Level&, const Solution&);
std::vector<Joint> allJoints(const Level&, const Solution&);  // złącza poziomu i gracza

// Gdzie stanie `part` (typ i parametry) przy kursorze: część osiowa na istniejącej osi, koło zębate
// w zazębieniu z najbliższym kołem, inaczej węzeł siatki.
Snap snapPlacement(const PlacedPart& part, Vec2 cursor, const std::vector<const PlacedPart*>& others);

// Pary kół zębatych w zazębieniu (te same, które złoży Assembly) i punkt styku na linii osi. Zazębiają się tylko
// koła na osiach o wspólnym nośniku (planMachines ze złączy); koło przykręcone do bryły nie stoi na osi.
struct GearMesh {
  int a, b;
  Vec2 contact;
};
std::vector<GearMesh> findGearMeshes(const std::vector<const PlacedPart*>& parts, const std::vector<Joint>& joints = {});

}  // namespace game

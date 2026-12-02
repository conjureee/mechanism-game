// Plan montażu maszyn.

#pragma once

#include <map>
#include <vector>

#include "core/Vec2.h"
#include "game/Level.h"

namespace game {

// Montaż maszyn: które części tworzą jedną bryłę i na czym stoją osie. Czyste funkcje
// na danych poziomu: składa z nich Assembly, a edytor (kropka zazębienia) pyta o te same nośniki.

// Części skręcone śrubami w jedną bryłę złożoną. anchored: któraś śruba trzyma też świat (bryła statyczna).
struct MachineGroup {
  std::vector<int> parts;
  bool anchored = false;
};

inline constexpr int kWorldCarrier = -1;  // oś stoi w świecie, jak dotąd

// Oś: części osiowe w jednym punkcie (bez tych przykręconych do bryły, te są jej kształtem; obudowa przykręconego
// silnika jest w bryle, a wał zostaje osią). Nośnik: bryła z przykręconym silnikiem tej osi, albo bryła połączona
// z osią sworzniem w jej punkcie (do kSamePivot), inaczej świat.
struct AxlePlan {
  Vec2 pivot;
  std::vector<const PlacedPart*> parts;
  int carrierGroup = kWorldCarrier;  // indeks w groups
  int carrierJoint = -1;             // id sworznia, który jest zawiasem osi do nośnika (wtedy bez osobnego sworznia)
};

struct MachinePlan {
  std::vector<MachineGroup> groups;
  std::map<int, int> groupOf;  // id części -> indeks grupy
  std::vector<AxlePlan> axles;
  std::map<int, int> axleOf;   // id części osiowej -> indeks osi
};

MachinePlan planMachines(const std::vector<const PlacedPart*>&, const std::vector<Joint>&);

// Śruba w osi silnika mocuje tylko obudowę: część osiowa (koło, przekładnia) współosiowa z silnikiem
// z tej samej śruby zostaje na wale, choć leży w punkcie śruby. true: śruba `bolt` nie bierze części `part`.
bool boltLeavesOnShaft(const PlacedPart& part, const Joint& bolt, const std::vector<const PlacedPart*>& boltParts);

}  // namespace game

// Sprawdzanie celów poziomu w czasie biegu.

#include "game/Goal.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/Format.h"
#include "game/PartCatalog.h"

namespace game {

bool insideZone(Vec2 point, const Zone& zone) {
  return std::abs(point.x - zone.center.x) <= zone.half.x &&
         std::abs(point.y - zone.center.y) <= zone.half.y;
}

namespace {
constexpr int kSupplyWindowSteps = 24;  // okno poboru z sieci: 0,1 s

bool pressedAt(const Level& level, int buttonId, double t) {
  for (const ButtonPress& p : level.buttonPresses) {
    if (p.partId == buttonId && t >= p.tOnS - 1e-9 && t < p.tOffS - 1e-9) return true;
  }
  return false;
}

// Ostatnia zmiana stanu przycisku (wciśnięcie albo puszczenie) nie później niż t; 0 = start przebiegu.
double lastEdgeAt(const Level& level, int buttonId, double t) {
  double edge = 0.0;
  for (const ButtonPress& p : level.buttonPresses) {
    if (p.partId != buttonId) continue;
    for (const double e : {p.tOnS, p.tOffS}) {
      if (e <= t + 1e-9) edge = std::max(edge, e);
    }
  }
  return edge;
}

std::string partName(const Level& level, const SimBindings& b, int id) {
  if (const auto it = b.playerPartNames.find(id); it != b.playerPartNames.end()) return it->second;
  for (const PlacedPart& p : level.fixedParts) {
    if (p.id != id) continue;
    if (const PartType* t = findPartType(p.type)) return std::string(t->displayName) + " poziomu";
  }
  return "część " + std::to_string(id);
}
}  // namespace

void GoalTracker::fail(std::string reason) {
  failed_ = true;
  failReason_ = std::move(reason);
}

void GoalTracker::update(const Level& level, const sim::Simulation& sim, const SimBindings& b) {
  if (achieved_ || failed_) return;
  if (level.goal.noDamage) {
    bool supplyTripped = false;
    for (const auto& [id, ref] : b.components) {
      if (!sim.readout(ref).broken) continue;
      if (level.goal.noDamageAllowFuses && b.fuses.count(id) != 0) continue;  // bezpiecznik robi swoje
      if (b.radios.count(id) != 0) continue;  // radio ocenia cel „impuls”
      if (b.supplies.count(id) != 0) {  // zasilacz nie spłonął, tylko wyłączył się z przeciążenia
        supplyTripped = true;
        continue;
      }
      return fail("spalona część: " + partName(level, b, id));
    }
    for (const auto* group : {&b.wires, &b.traces}) {
      for (const auto& [id, ref] : *group) {
        if (sim.readout(ref).broken) return fail(group == &b.wires ? "przepalony przewód" : "przepalona ścieżka");
      }
    }
    // zwarcie wyłącza zasilacz, a przy okazji coś mogło się spalić: najpierw komunikat o spalonej części
    if (supplyTripped) return fail("zasilacz wyłączył się z przeciążenia");
  }
  if (level.goal.maxSupplyA > 0.0) {
    for (const PlacedPart& p : level.fixedParts) {
      const PartType* type = findPartType(p.type);
      if (type == nullptr || (type->kind != PartKind::AcSource && type->kind != PartKind::DcSupply)) continue;
      if (const auto it = b.components.find(p.id); it != b.components.end()) {
        supplyWindowA_ += std::abs(sim.readout(it->second).current);
      }
    }
    if (++supplySteps_ == kSupplyWindowSteps) {
      const double mean = supplyWindowA_ / kSupplyWindowSteps;
      supplyWindowA_ = 0.0;
      supplySteps_ = 0;
      if (mean > level.goal.maxSupplyA) {
        return fail("pobór z sieci " + formatDecimal(mean, 2) + " A ponad limit " + formatDecimal(level.goal.maxSupplyA, 2) + " A");
      }
    }
  }
  if (const auto& w = level.goal.weld) {  // spaw, a potem afterS bez szkód
    const auto it = b.components.find(w->partId);
    if (weldedAtS_ < 0.0 && it != b.components.end() && sim.readout(it->second).welded) {
      weldedAtS_ = sim.readout(it->second).weldedAtS;
    }
    lightsOn_ = true;
    inZone_ = weldedAtS_ >= 0.0;
    heldForS_ = inZone_ ? sim.time() - weldedAtS_ : 0.0;
    if (inZone_ && heldForS_ >= w->afterS - 1e-9) {
      achieved_ = true;
      achievedAtS_ = sim.time();
    } else if (!inZone_ && sim.time() >= level.timeLimitS - 1e-9) {
      return fail("kawałki się nie zespawały");
    }
    return;
  }
  if (const auto& pg = level.goal.pulse) {  // bliskie radio spalone, dalekie całe
    const auto broken = [&](int id) {
      const auto it = b.components.find(id);
      return it != b.components.end() && sim.readout(it->second).broken;
    };
    for (const int id : pg->intact) {
      if (broken(id)) return fail("spaliło się radio, które miało przetrwać (część " + std::to_string(id) + ")");
    }
    const bool allBurnt = std::all_of(pg->burn.begin(), pg->burn.end(), broken);
    if (allBurnt && burntAtS_ < 0.0) burntAtS_ = sim.time();
    lightsOn_ = true;
    inZone_ = burntAtS_ >= 0.0;
    heldForS_ = inZone_ ? sim.time() - burntAtS_ : 0.0;
    if (inZone_ && heldForS_ >= pg->afterS - 1e-9) {
      achieved_ = true;
      achievedAtS_ = sim.time();
    } else if (!inZone_ && sim.time() >= level.timeLimitS - 1e-9) {
      return fail("radio do spalenia jest całe");
    }
    return;
  }
  if (const auto& bg = level.goal.backup) {  // ogniwa czekają, a po zaniku sieci lampa świeci
    const double t = sim.time();
    double offAt = level.timeLimitS;
    for (const SourceOff& off : level.sourceSchedule) {
      if (off.partId == bg->sourcePartId) offAt = std::min(offAt, off.tOffS);
    }
    lightsOn_ = true;
    if (t < offAt - 1e-9) {
      inZone_ = false;
      if (t >= bg->settleS - 1e-9) {  // start: kondensatory się ładują
        if (cellWindowA_.empty()) cellWindowA_.assign(b.batteries.size(), {0.0, 0.0});
        size_t i = 0;
        for (const int id : b.batteries) {
          const double current = sim.readout(b.components.at(id)).current;  // > 0: ogniwo oddaje prąd
          cellWindowA_[i].first += std::abs(current);
          cellWindowA_[i++].second += current;
        }
        if (++cellSteps_ == kSupplyWindowSteps) {
          i = 0;
          for (const int id : b.batteries) {
            const double mean = cellWindowA_[i].first / kSupplyWindowSteps;
            const bool charging = cellWindowA_[i].second < 0.0;
            cellWindowA_[i++] = {0.0, 0.0};
            if (mean > bg->maxCellA) {
              const std::string what = charging ? "sieć wpycha prąd wstecz w ogniwa (" : "ogniwa oddają prąd mimo działającej sieci (";
              return fail(what + partName(level, b, id) + ": " + formatDecimal(mean, 3) + " A, " + formatDecimal(t, 2) +
                          " s) — mają czekać na jej zanik");
            }
          }
          cellSteps_ = 0;
        }
      }
      return;
    }
    inZone_ = true;
    if (t < offAt + bg->settleS - 1e-9) return;  // czas na przełączenie
    const auto it = b.components.find(bg->lampPartId);
    if (it == b.components.end() || sim.readout(it->second).light < bg->minLight) {
      return fail("lampa nie świeci po zaniku sieci (" + formatDecimal(t, 2) + " s)");
    }
    heldForS_ = t - offAt - bg->settleS;
    if (heldForS_ >= bg->holdS - 1e-9) {
      achieved_ = true;
      achievedAtS_ = t;
    }
    return;
  }
  if (const auto& f = level.goal.follow) {
    const double t = sim.time();
    if (t - lastEdgeAt(level, f->buttonPartId, t) >= f->settleS - 1e-9) {
      const auto it = b.components.find(f->loadPartId);
      const bool on = it != b.components.end() && sim.readout(it->second).light >= f->minLight;
      const bool pressed = pressedAt(level, f->buttonPartId, t);
      if (on != pressed) {
        return fail(pressed ? "obciążenie nie działa przy wciśniętym przycisku (" + formatDecimal(t, 2) + " s)"
                            : "obciążenie działa przy puszczonym przycisku (" + formatDecimal(t, 2) + " s)");
      }
    }
    lightsOn_ = true;
    inZone_ = true;
    if (t >= level.timeLimitS - 1e-9) {  // przetrwał cały przebieg
      achieved_ = true;
      achievedAtS_ = t;
    }
    return;
  }
  inZone_ = true;
  if (level.goal.bodyPartId != 0) {  // ciało swobodne, bryła na prowadnicy (tłok) albo bryła maszyny
    std::optional<Vec2> position;
    if (const auto body = b.bodies.find(level.goal.bodyPartId); body != b.bodies.end()) {
      position = sim.physics().bodyPosition(body->second);
    } else if (const auto slider = b.sliders.find(level.goal.bodyPartId); slider != b.sliders.end()) {
      position = sim.physics().bodyPosition(sim.physics().sliderBody(slider->second));
    } else if (b.machineBodies.count(level.goal.bodyPartId) != 0) {
      // część poziomu na bryle maszyny (np. skrzynia przykręcona do wózka): jej pos jedzie z bryłą
      const auto part = std::find_if(level.fixedParts.begin(), level.fixedParts.end(),
                                     [&](const PlacedPart& p) { return p.id == level.goal.bodyPartId; });
      if (part != level.fixedParts.end()) position = partPose(sim, b, *part).pos;
    }
    inZone_ = position && insideZone(*position, level.goal.zone);
  }
  lightsOn_ = true;
  for (const LightGoal& g : level.goal.lights) {
    const auto it = b.components.find(g.partId);
    lightsOn_ = lightsOn_ && it != b.components.end() && sim.readout(it->second).light >= g.minLight;
  }
  if (sim.time() < level.goal.darkUntilS) {  // za wcześnie: którekolwiek światło celu zapalone = porażka
    for (const LightGoal& g : level.goal.lights) {
      const auto it = b.components.find(g.partId);
      if (it != b.components.end() && sim.readout(it->second).light >= g.minLight) {
        return fail("światło zapaliło się przed czasem (" + formatDecimal(level.goal.darkUntilS, 1) + " s)");
      }
    }
    lightsOn_ = false;  // przed tą chwilą światła nie zaliczają celu
  }
  heldForS_ = inZone_ && lightsOn_ ? heldForS_ + sim::kStepDt : 0.0;
  if (heldForS_ >= level.goal.holdSeconds - 1e-9) held_ = true;
  if (held_ && sim.time() >= level.goal.surviveUntilS - 1e-9) {  // po celu jeszcze przetrwać do surviveUntilS
    achieved_ = true;
    achievedAtS_ = sim.time();
  } else if (!held_ && level.goal.surviveUntilS > 0.0 && sim.time() >= level.goal.surviveUntilS - 1e-9) {
    return fail("światło nie świeciło wystarczająco długo przed " + formatDecimal(level.goal.surviveUntilS, 1) + " s");
  }
}

}  // namespace game

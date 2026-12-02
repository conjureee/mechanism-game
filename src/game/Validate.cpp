// Sprawdzanie poprawności poziomu i rozwiązania.

#include "game/Validate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

#include "core/Format.h"
#include "game/Assembly.h"
#include "game/Board.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"

namespace game {

namespace {

std::string format(const char* fmt, double a, double b) {
  char buf[128];
  std::snprintf(buf, sizeof(buf), fmt, a, b);
  return buf;
}

bool overlaps(const Level& level, const PlacedPart& p, const PartType& tp, const PlacedPart& q, const PartType& tq) {
  constexpr float kTouch = 1e-4f;  // stykające się krawędzie nie nachodzą
  // belki mogą nachodzić na wszystko, a części w różnych warstwach leżą w różnych płaszczyznach
  if (tp.kind == PartKind::Beam || tq.kind == PartKind::Beam || p.layer != q.layer) return false;
  // płytka: korpusy obudów w prawdziwych wymiarach (zworka to drut nad płytką, nie nachodzi na nic)
  if (level.board && (tp.kind == PartKind::Jumper || tq.kind == PartKind::Jumper)) return false;
  const BodyBox bp = partBox(level, p), bq = partBox(level, q);
  return std::abs(bp.center.x - bq.center.x) < bp.half.x + bq.half.x - kTouch &&
         std::abs(bp.center.y - bq.center.y) < bp.half.y + bq.half.y - kTouch;
}

// Koło (tarcza na osi) a obrócony prostokąt terenu.
bool discHitsTerrain(Vec2 center, float radius, const TerrainBox& t) {
  const float angle = t.angleDeg * 3.14159265f / 180.f;
  const Vec2 local = (center - t.center).rotated(-angle);
  const Vec2 nearest{std::clamp(local.x, -t.half.x, t.half.x), std::clamp(local.y, -t.half.y, t.half.y)};
  return (local - nearest).length() < radius - 1e-4f;
}

float discRadius(const PartType& t, const PlacedPart& p) {
  if (t.kind == PartKind::Gear) return gearRadius(t, p);
  if (t.kind == PartKind::Wheel || t.kind == PartKind::Ball) return wheelRadius(t, p);
  return 0.f;
}

// Parametry z suwaków: znane typowi, w zakresie typu, na siatce kroku i w zakresie dozwolonym przez poziom.
using ParamLimits = std::map<std::string, std::pair<double, double>>;
void checkParams(const ParamLimits& limits, const PlacedPart& p, const PartType& type, const std::string& name,
                 std::vector<std::string>& errors) {
  for (const auto& [key, value] : p.params) {
    const ParamDef* def = findParam(type, key);
    if (def == nullptr) {
      errors.push_back(name + ": nieznany parametr " + key);
      continue;
    }
    const std::string label = std::string(def->label);
    if (!std::isfinite(value) || value < def->min - 1e-9 || value > def->max + 1e-9) {
      errors.push_back(name + ": parametr " + label + " = " + formatDecimal(value, def->decimals) +
                       " poza zakresem " + formatDecimal(def->min, def->decimals) + "–" +
                       formatDecimal(def->max, def->decimals));
      continue;
    }
    const double steps = (value - def->min) / def->step;
    if (!def->values.empty()) {
      const bool listed = std::any_of(def->values.begin(), def->values.end(),
                                      [&](double v) { return std::abs(v - value) <= 1e-9 * std::max(1.0, v); });
      if (!listed) errors.push_back(name + ": parametr " + label + " spoza listy wartości");
    } else if (type.kind != PartKind::Beam && std::abs(steps - std::round(steps)) > 1e-6) {
      errors.push_back(name + ": parametr " + label + " poza krokiem " + formatDecimal(def->step, def->decimals));
    }
    const auto limit = limits.find(std::string(type.id) + "." + key);
    if (limit != limits.end() &&
        (value < limit->second.first - 1e-9 || value > limit->second.second + 1e-9)) {
      errors.push_back(name + ": parametr " + label + " = " + formatDecimal(value, def->decimals) +
                       " niedozwolony w tym poziomie (" + formatDecimal(limit->second.first, def->decimals) + "–" +
                       formatDecimal(limit->second.second, def->decimals) + ")");
    }
  }
}

// Prostokąt osiowy (obrys części) a obrócony prostokąt terenu: narożniki jednego w drugim
// albo środek w środku, wystarcza dla obrysów części (kilka-kilkadziesiąt cm).
bool boxHitsTerrain(Vec2 center, Vec2 half, const TerrainBox& t) {
  constexpr float kTouch = 1e-4f;
  const float angle = t.angleDeg * 3.14159265f / 180.f;
  const auto inTerrain = [&](Vec2 w) {
    const Vec2 local = (w - t.center).rotated(-angle);
    return std::abs(local.x) < t.half.x - kTouch && std::abs(local.y) < t.half.y - kTouch;
  };
  const auto inPart = [&](Vec2 w) {
    return std::abs(w.x - center.x) < half.x - kTouch && std::abs(w.y - center.y) < half.y - kTouch;
  };
  for (float sx : {-1.f, 0.f, 1.f}) {
    for (float sy : {-1.f, 0.f, 1.f}) {
      if (inTerrain(center + Vec2{sx * half.x, sy * half.y})) return true;
      if (inPart(t.center + Vec2{sx * t.half.x, sy * t.half.y}.rotated(angle))) return true;
    }
  }
  return false;
}

// Części z bryłą prostokątną (ciężarek, sprężyna, tłok, dźwignia na starcie) nie mogą stać w terenie.
bool solidPartInTerrain(const PlacedPart& p, const PartType& t, const Level& level) {
  if (t.kind != PartKind::Weight && t.kind != PartKind::Spring && t.kind != PartKind::Piston &&
      t.kind != PartKind::Lever) {
    return false;
  }
  const Vec2 half = footprintHalf(t, p);
  return std::any_of(level.terrain.begin(), level.terrain.end(), [&](const TerrainBox& box) {
    return box.half.x > 0.f && box.half.y > 0.f && boxHitsTerrain(p.pos, half, box);
  });
}

bool insideBounds(const Level& level, const PlacedPart& p, const PartType& t, const Zone& bounds) {
  if (t.kind == PartKind::Beam) {  // belka: oba końce w obszarze (pos to początek, nie środek)
    const auto [a, b] = beamEnds(p);
    const auto in = [&](Vec2 v) {
      return std::abs(v.x - bounds.center.x) <= bounds.half.x + 1e-4f && std::abs(v.y - bounds.center.y) <= bounds.half.y + 1e-4f;
    };
    return in(a) && in(b);
  }
  const BodyBox box = partBox(level, p);
  return std::abs(box.center.x - bounds.center.x) + box.half.x <= bounds.half.x + 1e-4f &&
         std::abs(box.center.y - bounds.center.y) + box.half.y <= bounds.half.y + 1e-4f;
}

void checkLayer(const PlacedPart& p, const std::string& name, std::vector<std::string>& errors) {
  if (p.layer < 0 || p.layer > 2) errors.push_back(name + ": warstwa " + std::to_string(p.layer) + " poza zakresem 0–2");
}

// Złącza: znane części, punkt na każdej z nich (belka: 1 cm od osi), sworzeń łączy co najmniej dwie części albo świat.
void checkJoints(const Level& level, const std::vector<Joint>& joints, const std::map<int, const PlacedPart*>& byId,
                 bool fixed, std::set<int>& jointIds, std::vector<std::string>& errors) {
  for (const Joint& j : joints) {
    const std::string name = std::string(fixed ? "złącze poziomu " : "złącze ") + std::to_string(j.id);
    if (!jointIds.insert(j.id).second) errors.push_back("powtórzony identyfikator złącza " + std::to_string(j.id));
    if (j.anchored && !onTerrain(level, j.pos)) errors.push_back(name + ": złącze z terenem musi leżeć na terenie");
    if (j.kind == JointKind::Pin && !j.anchored && j.parts.size() < 2) {
      errors.push_back(name + ": sworzeń łączy co najmniej dwie części albo część ze światem");
    }
    int boltLayer = -1;  // śruba robi jedną bryłę, a bryła ma jedną warstwę kolizji
    bool layersDiffer = false;
    for (int id : j.parts) {
      const auto it = byId.find(id);
      if (it == byId.end()) {
        errors.push_back(name + ": brak części " + std::to_string(id));
        continue;
      }
      if (!partContains(*it->second, j.pos)) {
        errors.push_back(name + ": punkt złącza nie leży na części " + std::to_string(id));
      }
      if (boltLayer < 0) boltLayer = it->second->layer;
      layersDiffer = layersDiffer || it->second->layer != boltLayer;
    }
    if (j.kind == JointKind::Bolt && layersDiffer) {
      errors.push_back(name +
                       ": śruba łączy części z różnych warstw (połącz je sworzniem albo przenieś do jednej warstwy)");
    }
  }
}

// Dwa złącza w jednym punkcie (bliżej niż kOnTerrainTolerance): edytor na to nie pozwala, więc plik też nie.
void checkJointPoints(const std::vector<Joint>& fixedJoints, const std::vector<Joint>& joints,
                      std::vector<std::string>& errors) {
  std::vector<const Joint*> all;
  for (const Joint& j : fixedJoints) all.push_back(&j);
  for (const Joint& j : joints) all.push_back(&j);
  for (size_t a = 0; a < all.size(); ++a) {
    for (size_t b = a + 1; b < all.size(); ++b) {
      if ((all[a]->pos - all[b]->pos).length() >= kOnTerrainTolerance) continue;
      errors.push_back("złącza " + std::to_string(all[a]->id) + " i " + std::to_string(all[b]->id) +
                       " w jednym punkcie (jedno złącze może łączyć kilka części)");
    }
  }
}

// Limity złączy gracza z zestawu poziomu; klucz nieobecny = bez limitu.
void checkJointLimits(const Level& level, const Solution& solution, std::vector<std::string>& errors) {
  const auto count = [&](auto pred) { return std::count_if(solution.joints.begin(), solution.joints.end(), pred); };
  const struct {
    std::string_view key, name;
    long long used;
  } limits[] = {
      {kInventoryBolt, "śrub", count([](const Joint& j) { return j.kind == JointKind::Bolt; })},
      {kInventoryPin, "sworzni", count([](const Joint& j) { return j.kind == JointKind::Pin; })},
      {kInventoryAnchor, "złączy z terenem", count([](const Joint& j) { return j.anchored; })},
  };
  for (const auto& l : limits) {
    const auto it = level.inventory.find(std::string(l.key));
    if (it == level.inventory.end() || l.used <= it->second) continue;
    errors.push_back("przekroczony limit " + std::string(l.name) + ": " + std::to_string(l.used) + " z " +
                     std::to_string(it->second));
  }
}

void checkPhysics(const Level& level, std::vector<std::string>& errors) {
  if (!std::isfinite(level.gravity) || level.gravity < 0.0 || level.gravity > 20.0) {
    errors.push_back("grawitacja musi być od 0 do 20 m/s²");
  }
  if (level.physicsSubsteps < 1 || level.physicsSubsteps > 64) {
    errors.push_back("podkroki fizyki muszą być od 1 do 64");
  }
  if (!std::isfinite(level.pinDamping) || level.pinDamping < 0.0 || level.pinDamping > 1.0) {
    errors.push_back("tarcie w sworzniach musi być od 0 do 1 N·m·s/rad");
  }
}

}  // namespace

bool onTerrain(const Level& level, Vec2 point) {
  return std::any_of(level.terrain.begin(), level.terrain.end(), [&](const TerrainBox& t) {
    const Vec2 local = (point - t.center).rotated(-t.angleDeg * 3.14159265f / 180.f);
    return std::abs(local.x) <= t.half.x + kOnTerrainTolerance && std::abs(local.y) <= t.half.y + kOnTerrainTolerance;
  });
}

std::vector<std::string> validate(const Level& level, const Solution& solution) {
  std::vector<std::string> errors;
  checkPhysics(level, errors);
  if (solution.levelId != level.id) {
    errors.push_back("rozwiązanie dotyczy innego poziomu (" + solution.levelId + ")");
  }
  if (level.plotPartId) {  // część na wykresie pokazu musi istnieć i mieć prąd
    const PlacedPart* plotted = nullptr;
    for (const PlacedPart* p : allParts(level, solution)) {
      if (p->id == *level.plotPartId) plotted = p;
    }
    const PartType* t = plotted != nullptr ? findPartType(plotted->type) : nullptr;
    if (t == nullptr || t->category != PartCategory::Electric) {
      errors.push_back("plot_part_id " + std::to_string(*level.plotPartId) + " nie wskazuje części elektrycznej");
    }
  }

  // wszystkie części (poziomu i gracza) po identyfikatorze
  std::map<int, const PlacedPart*> byId;
  for (const PlacedPart& p : level.fixedParts) byId[p.id] = &p;
  std::map<std::string, int> used;
  for (const PlacedPart& p : solution.parts) {
    if (!byId.emplace(p.id, &p).second) {
      errors.push_back("powtórzony identyfikator części " + std::to_string(p.id));
    }
    const PartType* type = findPartType(p.type);
    if (type == nullptr) {
      errors.push_back("nieznana część: " + p.type);
      continue;
    }
    ++used[p.type];
    checkLayer(p, "część " + std::to_string(p.id) + " (" + std::string(type->displayName) + ")", errors);
    checkParams(level.paramLimits, p, *type, "część " + std::to_string(p.id) + " (" + std::string(type->displayName) + ")",
                errors);
    const float radius = type->kind == PartKind::Ball ? 0.f : discRadius(*type, p);
    for (const TerrainBox& t : level.terrain) {
      if (radius > 0.f && discHitsTerrain(p.pos, radius, t)) {
        errors.push_back("część " + std::to_string(p.id) + " (" + std::string(type->displayName) +
                         ") nachodzi na teren");
        break;
      }
    }
    if (!insideBounds(level, p, *type, level.bounds)) {
      errors.push_back("część " + std::to_string(p.id) + " (" + std::string(type->displayName) +
                       ") poza obszarem poziomu");
    }
    if (solidPartInTerrain(p, *type, level)) {
      errors.push_back("część " + std::to_string(p.id) + " (" + std::string(type->displayName) +
                       ") nachodzi na teren");
    }
  }

  for (const auto& [typeId, count] : used) {
    if (level.sandbox) break;  // piaskownica: bez zestawu
    const auto it = level.inventory.find(typeId);
    const int limit = it == level.inventory.end() ? 0 : it->second;
    if (count > limit) {
      errors.push_back("przekroczony limit części " + std::string(findPartType(typeId)->displayName) +
                       ": " + std::to_string(count) + " z " + std::to_string(limit));
    }
  }

  // nachodzenie: tylko części nie-osiowe (osie leżą w innych płaszczyznach)
  std::vector<std::pair<const PlacedPart*, const PartType*>> solid;
  for (const auto& [id, p] : byId) {
    const PartType* type = findPartType(p->type);
    if (type != nullptr && !type->axleMounted) solid.emplace_back(p, type);
  }
  for (size_t i = 0; i < solid.size(); ++i) {
    for (size_t j = i + 1; j < solid.size(); ++j) {
      if (overlaps(level, *solid[i].first, *solid[i].second, *solid[j].first, *solid[j].second)) {
        errors.push_back("części " + std::to_string(solid[i].first->id) + " i " +
                         std::to_string(solid[j].first->id) + " nachodzą na siebie");
      }
    }
  }

  std::set<int> jointIds;
  checkJoints(level, level.fixedJoints, byId, true, jointIds, errors);
  checkJoints(level, solution.joints, byId, false, jointIds, errors);
  checkJointPoints(level.fixedJoints, solution.joints, errors);
  if (!level.sandbox) checkJointLimits(level, solution, errors);

  double totalWire = 0.0;
  std::set<int> wireIds;
  for (const WireDef& w : solution.wires) {
    const std::string name = "przewód " + std::to_string(w.id);
    totalWire += wireLength(w);
    if (!wireIds.insert(w.id).second) errors.push_back("powtórzony identyfikator przewodu " + std::to_string(w.id));
    const bool knownSection = std::any_of(std::begin(kWireCrossSectionsMm2), std::end(kWireCrossSectionsMm2),
                                          [&](double s) { return s == w.crossSectionMm2; });
    if (!knownSection) errors.push_back(name + ": niedostępny przekrój " + formatDecimal(w.crossSectionMm2, 2) + " mm²");
    if (level.maxWireSectionMm2 > 0.0 && w.crossSectionMm2 > level.maxWireSectionMm2 + 1e-9) {
      errors.push_back(name + ": przekrój " + formatDecimal(w.crossSectionMm2, 2) + " mm² ponad limit poziomu " +
                       formatDecimal(level.maxWireSectionMm2, 2) + " mm²");
    }
    if (w.path.size() < 2) errors.push_back(name + ": za krótka ścieżka (potrzebne co najmniej 2 punkty)");
    for (int end = 0; end < 2; ++end) {
      const Endpoint& e = end == 0 ? w.a : w.b;
      const auto it = byId.find(e.partId);
      const PartType* type = it == byId.end() ? nullptr : findPartType(it->second->type);
      if (type == nullptr) {
        errors.push_back(name + ": brak części " + std::to_string(e.partId));
      } else if (e.terminal < 0 || e.terminal >= static_cast<int>(type->terminals.size())) {
        errors.push_back(name + ": część " + std::to_string(e.partId) + " nie ma zacisku " + std::to_string(e.terminal));
      } else if (w.path.size() >= 2) {
        // ścieżka musi zaczynać się i kończyć na zaciskach, inaczej przewód „za darmo” (długość, koszt)
        const Vec2 point = end == 0 ? w.path.front() : w.path.back();
        if ((point - terminalWorldPos(*it->second, e.terminal)).length() > 1e-3f) {
          errors.push_back(name + ": koniec nie leży na zacisku części " + std::to_string(e.partId));
        }
      }
    }
  }
  if (!level.sandbox && totalWire > level.wireBudgetM + 1e-6) {
    errors.push_back(format("przekroczony zapas przewodu: %.2f m z %.2f m", totalWire, level.wireBudgetM));
  }
  for (std::string& e : validateBoard(level, solution)) errors.push_back(std::move(e));
  return errors;
}

bool isValidLevelId(std::string_view id) {
  if (id.empty() || id.size() > 40) return false;
  return std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
  });
}

std::vector<std::string> validateLevel(const Level& level) {
  std::vector<std::string> errors;
  if (!isValidLevelId(level.id)) {
    errors.push_back("niepoprawne id poziomu „" + level.id + "” (dozwolone: a–z, 0–9, _; do 40 znaków)");
  }
  if (level.name.empty()) errors.push_back("poziom nie ma nazwy");
  if (level.board) {  // ścieżki poziomu po rastrze, bez skrzyżowań, z numerami poniżej numerów gracza
    for (std::string& e : validateBoard(level, Solution{level.id})) errors.push_back("płytka poziomu: " + e);
    for (const Trace& t : level.traces) {
      if (t.id <= 0 || t.id >= 100) errors.push_back("ścieżka poziomu " + std::to_string(t.id) + ": numer musi być od 1 do 99");
    }
  } else if (!level.traces.empty()) {
    errors.push_back("ścieżki poziomu są tylko na płytce");
  }
  if (level.bounds.half.x <= 0.f || level.bounds.half.y <= 0.f) errors.push_back("granice poziomu mają zerowy rozmiar");
  for (size_t i = 0; i < level.terrain.size(); ++i) {
    const TerrainBox& t = level.terrain[i];
    if (t.half.x <= 0.f || t.half.y <= 0.f) errors.push_back("teren " + std::to_string(i + 1) + " ma zerowy rozmiar");
  }

  std::set<int> ids;
  std::vector<std::pair<const PlacedPart*, const PartType*>> solid;
  for (const PlacedPart& p : level.fixedParts) {
    const std::string name = "część poziomu " + std::to_string(p.id);
    if (p.id < 1 || p.id > 99) errors.push_back(name + ": id musi być od 1 do 99");
    if (!ids.insert(p.id).second) errors.push_back("powtórzone id części poziomu " + std::to_string(p.id));
    const PartType* type = findPartType(p.type);
    if (type == nullptr) {
      errors.push_back(name + ": nieznany typ " + p.type);
      continue;
    }
    if (!insideBounds(level, p, *type, level.bounds)) errors.push_back(name + " poza obszarem poziomu");
    if (solidPartInTerrain(p, *type, level)) errors.push_back(name + " nachodzi na teren");
    checkLayer(p, name, errors);
    checkParams({}, p, *type, name, errors);  // części poziomu: tylko zakres typu
    const float radius = discRadius(*type, p);
    for (const TerrainBox& t : level.terrain) {
      if (radius > 0.f && t.half.x > 0.f && t.half.y > 0.f && discHitsTerrain(p.pos, radius, t)) {
        errors.push_back(name + " nachodzi na teren");
        break;
      }
    }
    if (!type->axleMounted) solid.emplace_back(&p, type);
  }
  for (size_t i = 0; i < solid.size(); ++i) {
    for (size_t j = i + 1; j < solid.size(); ++j) {
      if (overlaps(level, *solid[i].first, *solid[i].second, *solid[j].first, *solid[j].second)) {
        errors.push_back("części poziomu " + std::to_string(solid[i].first->id) + " i " +
                         std::to_string(solid[j].first->id) + " nachodzą na siebie");
      }
    }
  }

  const auto fixedPart = [&](int id) -> const PlacedPart* {
    const auto it = std::find_if(level.fixedParts.begin(), level.fixedParts.end(),
                                 [&](const PlacedPart& p) { return p.id == id; });
    return it == level.fixedParts.end() ? nullptr : &*it;
  };
  std::map<int, const PlacedPart*> fixedById;
  for (const PlacedPart& p : level.fixedParts) fixedById[p.id] = &p;
  std::set<int> jointIds;
  checkJoints(level, level.fixedJoints, fixedById, true, jointIds, errors);
  checkJointPoints(level.fixedJoints, {}, errors);
  checkPhysics(level, errors);
  if (!level.sandbox) {  // piaskownica nie ma celu
    if (level.goal.bodyPartId == 0 && level.goal.lights.empty() && !level.goal.follow && !level.goal.weld &&
        !level.goal.pulse && !level.goal.backup) {
      errors.push_back("poziom nie ma celu: brak ciała celu i świateł do zapalenia");
    }
    if (level.goal.bodyPartId != 0) {
      const PlacedPart* body = fixedPart(level.goal.bodyPartId);
      const PartType* t = body == nullptr ? nullptr : findPartType(body->type);
      if (body == nullptr) {
        errors.push_back("brak ciała celu (część " + std::to_string(level.goal.bodyPartId) + ")");
      } else if (t != nullptr && t->kind != PartKind::Ball && t->kind != PartKind::Weight && t->kind != PartKind::Piston) {
        errors.push_back("ciało celu (część " + std::to_string(body->id) + ") musi być kulką, ciężarkiem albo tłokiem");
      }
      if (level.goal.zone.half.x <= 0.f || level.goal.zone.half.y <= 0.f) errors.push_back("strefa celu ma zerowy rozmiar");
    }
    for (const LightGoal& g : level.goal.lights) {
      const std::string name = "cel świetlny (część " + std::to_string(g.partId) + ")";
      const PlacedPart* part = fixedPart(g.partId);
      const PartType* t = part == nullptr ? nullptr : findPartType(part->type);
      if (part == nullptr) {
        errors.push_back(name + ": brak takiej części poziomu");
      } else if (t != nullptr && t->kind != PartKind::Lamp && t->kind != PartKind::Led) {
        errors.push_back(name + ": ta część nie świeci");
      }
      if (g.minLight <= 0.0 || g.minLight > 2.0) errors.push_back(name + ": jasność musi być od 0 do 200%");
    }
    if (level.goal.darkUntilS < 0.0 || level.goal.darkUntilS + level.goal.holdSeconds >= level.timeLimitS) {
      errors.push_back("„ciemno do” musi być od 0 s i zostawić czas na cel przed limitem");
    }
    if (level.goal.surviveUntilS < 0.0 || level.goal.surviveUntilS >= level.timeLimitS ||
        (level.goal.surviveUntilS > 0.0 && level.goal.surviveUntilS < level.goal.holdSeconds)) {
      errors.push_back("„przetrwać do” musi być po czasie trzymania celu i przed limitem czasu");
    }
    if (level.goal.darkUntilS > 0.0 && level.goal.lights.empty()) {
      errors.push_back("„ciemno do” wymaga świateł w celu");
    }
    if (const auto& f = level.goal.follow) {  // obciążenie idzie za przyciskiem
      const PlacedPart* button = fixedPart(f->buttonPartId);
      const PlacedPart* load = fixedPart(f->loadPartId);
      const PartType* bt = button == nullptr ? nullptr : findPartType(button->type);
      const PartType* lt = load == nullptr ? nullptr : findPartType(load->type);
      if (bt == nullptr || bt->kind != PartKind::PushButton) errors.push_back("cel „za przyciskiem”: brak przycisku poziomu");
      if (lt == nullptr || (lt->kind != PartKind::Lamp && lt->kind != PartKind::Led)) {
        errors.push_back("cel „za przyciskiem”: obciążenie musi być żarówką albo diodą LED poziomu");
      }
      if (f->minLight <= 0.0 || f->minLight > 2.0) errors.push_back("cel „za przyciskiem”: jasność musi być od 0 do 200%");
      if (f->settleS < 0.0 || f->settleS >= level.timeLimitS) errors.push_back("cel „za przyciskiem”: zły czas ustalania");
    }
    if (const auto& w = level.goal.weld) {  // spaw kawałków stali poziomu
      const PlacedPart* pieces = fixedPart(w->partId);
      const PartType* pt = pieces == nullptr ? nullptr : findPartType(pieces->type);
      if (pt == nullptr || pt->kind != PartKind::WeldContact) errors.push_back("cel „spaw”: brak kawałków stali poziomu");
      if (w->afterS < 0.0 || w->afterS >= level.timeLimitS) errors.push_back("cel „spaw”: zły czas po spawie");
    }
    if (const auto& bg = level.goal.backup) {  // lampa poziomu i sieć, która zanika w każdym przebiegu
      const PlacedPart* lamp = fixedPart(bg->lampPartId);
      const PlacedPart* source = fixedPart(bg->sourcePartId);
      const PartType* lt = lamp == nullptr ? nullptr : findPartType(lamp->type);
      const PartType* st = source == nullptr ? nullptr : findPartType(source->type);
      if (lt == nullptr || (lt->kind != PartKind::Lamp && lt->kind != PartKind::Led)) {
        errors.push_back("cel „zasilanie awaryjne”: lampa musi być żarówką albo diodą LED poziomu");
      }
      if (st == nullptr || st->kind != PartKind::AcSource) errors.push_back("cel „zasilanie awaryjne”: brak źródła sieci poziomu");
      if (bg->minLight <= 0.0 || bg->minLight > 2.0) errors.push_back("cel „zasilanie awaryjne”: jasność musi być od 0 do 200%");
      if (level.medals.timeS > 0.0) {  // czas wyznacza zanik sieci, nie układ gracza, medal dostałby każdy
        errors.push_back("cel „zasilanie awaryjne”: poziom nie może dawać medalu za czas");
      }
      if (bg->holdS <= 0.0 || bg->settleS < 0.0 || bg->maxCellA <= 0.0) {
        errors.push_back("cel „zasilanie awaryjne”: czas świecenia i prąd ogniw muszą być dodatnie");
      }
      std::vector<std::pair<std::string, const std::vector<SourceOff>*>> runs{{"poziom", &level.sourceSchedule}};
      for (const LevelVariant& v : level.variants) {
        if (v.sourceSchedule) runs.push_back({"wariant „" + v.name + "”", &*v.sourceSchedule});
      }
      for (const auto& [name, schedule] : runs) {
        const auto off = std::find_if(schedule->begin(), schedule->end(), [&](const SourceOff& o) { return o.partId == bg->sourcePartId; });
        if (off == schedule->end()) {
          errors.push_back("cel „zasilanie awaryjne”: " + name + " nie wyłącza sieci");
        } else if (off->tOffS <= bg->settleS || off->tOffS + bg->settleS + bg->holdS > level.timeLimitS + 1e-9) {
          errors.push_back("cel „zasilanie awaryjne”: " + name + " — zanik sieci zostawia za mało czasu na świecenie");
        }
      }
    }
    if (const auto& pg = level.goal.pulse) {  // radia poziomu
      if (pg->burn.empty()) errors.push_back("cel „impuls”: brak radia do spalenia");
      std::vector<int> radioIds = pg->burn;
      radioIds.insert(radioIds.end(), pg->intact.begin(), pg->intact.end());
      for (const int id : radioIds) {
        const PlacedPart* radio = fixedPart(id);
        const PartType* rt = radio == nullptr ? nullptr : findPartType(radio->type);
        if (rt == nullptr || rt->kind != PartKind::Radio) errors.push_back("cel „impuls”: brak radia poziomu " + std::to_string(id));
      }
      if (pg->afterS < 0.0 || pg->afterS >= level.timeLimitS) errors.push_back("cel „impuls”: zły czas po spaleniu");
    }
    if (level.goal.maxSupplyA < 0.0) errors.push_back("limit poboru z sieci nie może być ujemny");
    if (level.goal.holdSeconds <= 0.0 && !level.goal.follow && !level.goal.weld && !level.goal.pulse && !level.goal.backup) {
      errors.push_back("czas w strefie celu musi być dodatni");
    }
    if (level.timeLimitS <= level.goal.holdSeconds) errors.push_back("limit czasu musi być dłuższy niż czas w strefie celu");
  }  // !sandbox
  // wyłączane mogą być tylko źródła przemienne poziomu (w poziomie i w każdym wariancie)
  const auto checkSchedule = [&](const std::vector<SourceOff>& schedule, const std::string& where) {
    for (const SourceOff& o : schedule) {
      const PlacedPart* source = fixedPart(o.partId);
      const PartType* st = source == nullptr ? nullptr : findPartType(source->type);
      if (st == nullptr) {
        errors.push_back(where + "brak źródła poziomu " + std::to_string(o.partId));
      } else if (st->kind != PartKind::AcSource) {
        errors.push_back(where + "część " + std::to_string(o.partId) + " nie jest źródłem przemiennym (zanik sieci)");
      }
      if (!std::isfinite(o.tOffS) || o.tOffS < 0.0) errors.push_back(where + "zły czas zaniku sieci");
    }
  };
  checkSchedule(level.sourceSchedule, "");
  std::set<std::string> variantNames;
  for (const LevelVariant& v : level.variants) {  // warianty czasu przycisku i parametrów części poziomu
    if (v.name.empty()) errors.push_back("wariant poziomu bez nazwy");
    if (v.name == "podstawowy") errors.push_back("nazwa wariantu „podstawowy” jest zarezerwowana dla przebiegu poziomu");
    if (!v.name.empty() && !variantNames.insert(v.name).second) errors.push_back("powtórzona nazwa wariantu „" + v.name + "”");
    for (const auto& [id, params] : v.params) {
      const PlacedPart* part = fixedPart(id);
      const PartType* type = part == nullptr ? nullptr : findPartType(part->type);
      if (type == nullptr) {
        errors.push_back("wariant „" + v.name + "”: brak części poziomu " + std::to_string(id));
        continue;
      }
      PlacedPart changed = *part;  // klucze znane typowi części, wartości w zakresie i na siatce suwaka
      changed.params = params;
      checkParams({}, changed, *type, "wariant „" + v.name + "”: część " + std::to_string(id) + " (" +
                                          std::string(type->displayName) + ")", errors);
    }
    checkSchedule(v.sourceSchedule.value_or(std::vector<SourceOff>{}), "wariant „" + v.name + "”: ");
    for (const ButtonPress& p : v.buttonPresses.value_or(std::vector<ButtonPress>{})) {
      if (p.tOffS <= p.tOnS) errors.push_back("wariant „" + v.name + "”: wciśnięcie kończy się przed początkiem");
    }
  }
  if (level.wireBudgetM < 0.0) errors.push_back("zapas przewodu nie może być ujemny");
  if (level.medals.timeS < 0.0 || level.medals.energyJ < 0.0 || level.medals.costZl < 0.0) {
    errors.push_back("progi medali nie mogą być ujemne");
  }
  for (const auto& [typeId, count] : level.inventory) {
    if (findPartType(typeId) == nullptr && !isJointInventoryKey(typeId)) {
      errors.push_back("zestaw: nieznana część " + typeId);
    }
    if (count < 0) errors.push_back("zestaw: ujemna liczba części " + typeId);
  }
  for (const auto& [key, range] : level.paramLimits) {
    const size_t dot = key.find('.');
    const PartType* type = dot == std::string::npos ? nullptr : findPartType(key.substr(0, dot));
    const ParamDef* def = type == nullptr ? nullptr : findParam(*type, key.substr(dot + 1));
    if (def == nullptr) {
      errors.push_back("zakres parametru: nieznany parametr " + key);
    } else if (range.first > range.second || range.first < def->min - 1e-9 || range.second > def->max + 1e-9) {
      errors.push_back("zakres parametru " + key + ": " + formatDecimal(range.first, def->decimals) + "–" +
                       formatDecimal(range.second, def->decimals) + " wychodzi poza " +
                       formatDecimal(def->min, def->decimals) + "–" + formatDecimal(def->max, def->decimals));
    }
  }
  return errors;
}

}  // namespace game

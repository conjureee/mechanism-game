// Płytka PCB: otwory, obudowy części, ścieżki miedziane.

#include "game/Board.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

#include "game/Assembly.h"
#include "game/Level.h"
#include "game/PartCatalog.h"

namespace game {

namespace {

constexpr float kOnHoleTolerance = 1e-5f;  // część stoi w otworze, gdy jej pos jest bliżej niż 0,01 mm od niego

Vec2 holeOrigin(const Level& level) {
  const Board& b = *level.board;
  const float pitch = holePitch(level);
  return level.bounds.center -
         Vec2{0.5f * static_cast<float>(b.w - 1) * pitch, 0.5f * static_cast<float>(b.h - 1) * pitch};
}

bool inside(const Board& b, Hole h) { return h.first >= 0 && h.first < b.w && h.second >= 0 && h.second < b.h; }

std::string holeText(Hole h) { return "(" + std::to_string(h.first) + ", " + std::to_string(h.second) + ")"; }

Hole rotateHole(std::pair<int, int> d, int rotationQuarter) {
  switch (((rotationQuarter % 4) + 4) % 4) {
    case 1: return {-d.second, d.first};
    case 2: return {-d.first, -d.second};
    case 3: return {d.second, -d.first};
    default: return d;
  }
}

// Otwór, w którym stoi część (pos dokładnie w otworze).
std::optional<Hole> baseHole(const Level& level, const PlacedPart& part) {
  const auto base = holeAt(level, part.pos);
  if (!base || (holeWorldPos(level, *base) - part.pos).length() >= kOnHoleTolerance) return std::nullopt;
  return base;
}

}  // namespace

float holePitch(const Level& level) {
  return static_cast<float>(level.board ? level.board->pitchM : kHolePitchM);
}

Vec2 holeWorldPos(const Level& level, Hole h) {
  if (!level.board) return level.bounds.center;
  const float pitch = holePitch(level);
  return holeOrigin(level) + Vec2{static_cast<float>(h.first) * pitch, static_cast<float>(h.second) * pitch};
}

std::optional<Hole> holeAt(const Level& level, Vec2 world) {
  if (!level.board) return std::nullopt;
  const Vec2 rel = (world - holeOrigin(level)) * (1.f / holePitch(level));
  const Hole h{static_cast<int>(std::lround(rel.x)), static_cast<int>(std::lround(rel.y))};
  if (!inside(*level.board, h)) return std::nullopt;
  return h;
}

std::vector<PinHole> pinHoles(const Level& level, const PlacedPart& part) {
  std::vector<PinHole> pins;
  if (!level.board) return pins;
  const PartType* type = findPartType(part.type);
  if (type == nullptr || !type->package) return pins;
  const auto base = baseHole(level, part);
  if (!base) return pins;
  const Package& pkg = *type->package;
  for (size_t i = 0; i < pkg.pins.size(); ++i) {
    const Hole d = rotateHole(pkg.pins[i], part.rotationQuarter);
    const Hole h{base->first + d.first, base->second + d.second};
    pins.push_back({inside(*level.board, h) ? std::optional<Hole>{h} : std::nullopt, static_cast<int>(i),
                    packagePinTerminal(pkg, i)});
  }
  return pins;
}

std::optional<Hole> terminalHole(const Level& level, const PlacedPart& part, int terminal) {
  for (const PinHole& p : pinHoles(level, part)) {
    if (p.terminal == terminal) return p.hole;
  }
  return std::nullopt;
}

std::map<Hole, std::pair<int, int>> terminalHoles(const Level& level, const Solution& solution) {
  std::map<Hole, std::pair<int, int>> holes;
  for (const std::vector<PlacedPart>* list : {&level.fixedParts, &solution.parts}) {
    for (const PlacedPart& p : *list) {
      for (const PinHole& pin : pinHoles(level, p)) {
        if (pin.hole && pin.terminal >= 0) holes.emplace(*pin.hole, std::pair{p.id, pin.terminal});
      }
    }
  }
  return holes;
}

std::optional<BodyBox> boardBody(const Level& level, const PlacedPart& part) {
  if (!level.board) return std::nullopt;
  const PartType* type = findPartType(part.type);
  if (type == nullptr || !type->package) return std::nullopt;
  const Vec2 c = rotateQuarter(type->package->bodyCenter, part.rotationQuarter);
  const Vec2 h = rotateQuarter(type->package->bodyHalf, part.rotationQuarter);
  return BodyBox{part.pos + c, {std::abs(h.x), std::abs(h.y)}};
}

BodyBox partBox(const Level& level, const PlacedPart& part) {
  if (const auto body = boardBody(level, part)) return *body;
  const PartType* type = findPartType(part.type);
  return {part.pos, type == nullptr ? Vec2{} : footprintHalf(*type, part)};
}

std::string pinoutText(const PartType& type) {
  if (!type.package) return {};
  return type.package->name + " — " + std::string(type.package->pinout);
}

std::vector<const Trace*> allTraces(const Level& level, const Solution& solution) {
  std::vector<const Trace*> out;
  for (const std::vector<Trace>* list : {&level.traces, &solution.traces}) {
    for (const Trace& t : *list) out.push_back(&t);
  }
  return out;
}

double traceLengthM(const Board& board, const Trace& trace) {
  return trace.cells.size() < 2 ? 0.0 : static_cast<double>(trace.cells.size() - 1) * board.pitchM;
}

sim::WireParams traceWireParams(const Board& board, const Trace& trace) {
  return {traceLengthM(board, trace), trace.widthMm * 1e-3 * kTraceThicknessM};
}

double traceOhms(const Board& board, const Trace& trace) {
  const sim::WireParams w = traceWireParams(board, trace);
  return sim::material(w.material).resistivity * w.lengthM / w.crossSectionM2;
}

std::vector<std::string> validateBoard(const Level& level, const Solution& solution) {
  std::vector<std::string> errors;
  if (!level.board) {
    if (!solution.traces.empty() || !level.traces.empty()) errors.push_back("ścieżki miedziane są tylko na płytce");
    return errors;
  }
  if (solution.format < kSolutionFormat) {  // stara skala: reszta błędów nic by graczowi nie powiedziała
    errors.emplace_back(kOldBoardSolutionError);
    return errors;
  }
  const Board& board = *level.board;
  if (!solution.wires.empty()) errors.push_back("na płytce zamiast przewodów są ścieżki");

  // nóżki części: każda w swoim otworze na płytce
  std::map<Hole, int> legs;  // otwór -> id części
  for (const std::vector<PlacedPart>* list : {&level.fixedParts, &solution.parts}) {
    for (const PlacedPart& p : *list) {
      const PartType* type = findPartType(p.type);
      if (type == nullptr) continue;
      const std::string name = "część " + std::to_string(p.id) + " (" + std::string(type->displayName) + ")";
      if (!type->package) {
        errors.push_back(name + ": nie ma obudowy do płytki");
        continue;
      }
      const std::vector<PinHole> pins = pinHoles(level, p);
      if (pins.empty()) {
        errors.push_back(name + ": nie stoi w otworze płytki");
        continue;
      }
      for (const PinHole& pin : pins) {
        const std::string leg = pin.terminal >= 0 ? std::string(type->terminals[pin.terminal].name)
                                                  : std::to_string(pin.pin + 1);
        if (!pin.hole) {
          errors.push_back(name + ": nóżka " + leg + " poza płytką");
        } else if (!legs.emplace(*pin.hole, p.id).second) {
          errors.push_back(name + ": nóżka " + leg + " w zajętym otworze " + holeText(*pin.hole));
        }
      }
    }
  }

  // ścieżki: po sąsiednich otworach, nie przez nóżki, bez skrzyżowań
  std::set<int> ids;
  std::map<Hole, std::vector<std::pair<int, bool>>> cells;  // otwór -> (id ścieżki, czy to jej koniec)
  for (const Trace* trace : allTraces(level, solution)) {
    const Trace& tr = *trace;
    const std::string name = "ścieżka " + std::to_string(tr.id);
    if (!ids.insert(tr.id).second) errors.push_back("powtórzony identyfikator ścieżki " + std::to_string(tr.id));
    if (std::find(std::begin(kTraceWidthsMm), std::end(kTraceWidthsMm), tr.widthMm) == std::end(kTraceWidthsMm)) {
      errors.push_back(name + ": niedostępna szerokość");
    }
    if (tr.cells.size() < 2) {
      errors.push_back(name + ": za krótka (potrzebne co najmniej 2 otwory)");
      continue;
    }
    bool adjacent = true, onBoard = true;
    std::set<Hole> seen;
    for (size_t i = 0; i < tr.cells.size(); ++i) {
      const Hole h = tr.cells[i];
      onBoard = onBoard && inside(board, h);
      if (i > 0) {
        const Hole prev = tr.cells[i - 1];
        adjacent = adjacent && std::abs(h.first - prev.first) + std::abs(h.second - prev.second) == 1;
      }
      if (!seen.insert(h).second) errors.push_back(name + ": dwa razy przechodzi przez otwór " + holeText(h));
      const bool end = i == 0 || i + 1 == tr.cells.size();
      if (!end && legs.contains(h)) errors.push_back(name + " przechodzi przez zajęty otwór " + holeText(h));
      cells[h].push_back({tr.id, end});
    }
    if (!onBoard) errors.push_back(name + ": wychodzi poza płytkę");
    if (!adjacent) errors.push_back(name + ": biegnie tylko poziomo i pionowo, po sąsiednich otworach");
  }
  std::set<std::pair<int, int>> crossings;
  for (const auto& [hole, users] : cells) {
    if (users.size() < 2) continue;
    // para przecina się, gdy choć jedna z nich biegnie przez otwór; same końce w otworze to węzeł
    for (size_t i = 0; i < users.size(); ++i) {
      for (size_t j = i + 1; j < users.size(); ++j) {
        if (users[i].second && users[j].second) continue;
        const std::pair ab{std::min(users[i].first, users[j].first), std::max(users[i].first, users[j].first)};
        if (ab.first == ab.second || !crossings.insert(ab).second) continue;
        errors.push_back("ścieżki " + std::to_string(ab.first) + " i " + std::to_string(ab.second) + " przecinają się w " +
                         holeText(hole) + " — skrzyżowanie wymaga zworki");
      }
    }
  }
  return errors;
}

}  // namespace game

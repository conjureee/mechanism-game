// Edytor budowy: trafianie w części, stawianie z duchem, przewody, ścieżki.

#include "app/Editor.h"

#include <algorithm>
#include <iterator>
#include <cmath>

#include "game/Assembly.h"
#include "game/Board.h"
#include "game/LevelIo.h"
#include "game/Machine.h"
#include "game/PartCatalog.h"
#include "game/Validate.h"

namespace app {

namespace {

constexpr float kTerminalHitRadius = 0.03f;
constexpr float kWireHitDistance = 0.02f;
constexpr float kJointHitRadius = 0.0125f;    // łeb śruby
constexpr float kJointPickPixels = 8.f;       // mały łeb przy oddalonym widoku: trafienie co najmniej 8 px

using PartList = const std::vector<game::PlacedPart>*;

float distanceToSegment(Vec2 p, Vec2 a, Vec2 b) {
  const Vec2 ab = b - a;
  const float len2 = ab.dot(ab);
  const float t = len2 > 0.f ? std::clamp((p - a).dot(ab) / len2, 0.f, 1.f) : 0.f;
  return (p - (a + ab * t)).length();
}

// Złącza gracza, potem poziomu, jedna lista do szukania po punkcie i identyfikatorze.
std::vector<const game::Joint*> jointsOf(const game::Level& level, const game::Solution& solution) {
  std::vector<const game::Joint*> joints;
  for (const game::Joint& j : solution.joints) joints.push_back(&j);
  for (const game::Joint& j : level.fixedJoints) joints.push_back(&j);
  return joints;
}

}  // namespace

Editor::Editor(const game::Level& level, game::Solution& solution) : level_(level), solution_(solution) {}

void Editor::selectPartType(std::string_view typeId) {
  cancel();
  tool_ = Tool::Place;
  placeType_ = typeId;
  if (const game::PartType* type = game::findPartType(typeId); type != nullptr && !placeParams_.contains(placeType_)) {
    placeParams_[placeType_] = game::defaultParams(*type, level_);
  }
}

const std::map<std::string, double>& Editor::placeParams() const {
  static const std::map<std::string, double> kNone;
  const auto it = placeParams_.find(placeType_);
  return it == placeParams_.end() ? kNone : it->second;
}

std::map<std::string, double> Editor::paramsFor(std::string_view typeId) const {
  if (const auto it = placeParams_.find(std::string(typeId)); it != placeParams_.end()) return it->second;
  const game::PartType* type = game::findPartType(typeId);
  return type == nullptr ? std::map<std::string, double>{} : game::defaultParams(*type, level_);
}

void Editor::setPlaceParam(std::string_view key, double value) {
  const game::PartType* type = game::findPartType(placeType_);
  const game::ParamDef* def = type == nullptr ? nullptr : game::findParam(*type, key);
  if (def == nullptr) return;
  placeParams_[placeType_][std::string(key)] = game::snapParam(*def, game::paramRange(*type, *def, level_), value);
}

void Editor::setWireSection(double mm2) {
  wireSection_ = game::nearestWireSection(mm2);
  // poziom może nie mieć grubszych przewodów w zestawie
  const double limit = level_.maxWireSectionMm2;
  if (limit > 0.0 && wireSection_ > limit) wireSection_ = game::nearestWireSection(limit);
}

bool Editor::setWireSectionOf(int wireId, double mm2) {
  game::Solution candidate = solution_;
  for (game::WireDef& w : candidate.wires) {
    if (w.id != wireId) continue;
    w.crossSectionMm2 = game::nearestWireSection(mm2);
    return tryCommit(candidate);
  }
  return false;
}

void Editor::stepPlaceParam(int direction) {
  if (tool_ == Tool::Trace) {  // ścieżka: sąsiednia szerokość z listy
    const auto* begin = std::begin(game::kTraceWidthsMm);
    const auto* end = std::end(game::kTraceWidthsMm);
    const auto index = std::find(begin, end, traceWidth_) - begin + direction;
    if (index >= 0 && index < end - begin) traceWidth_ = begin[index];
    return;
  }
  if (tool_ == Tool::Wire) {  // przewód: sąsiedni przekrój z listy
    const auto* begin = std::begin(game::kWireCrossSectionsMm2);
    const auto* end = std::end(game::kWireCrossSectionsMm2);
    const auto index = std::find(begin, end, wireSection_) - begin + direction;
    if (index < 0 || index >= end - begin) return;
    if (level_.maxWireSectionMm2 <= 0.0 || begin[index] <= level_.maxWireSectionMm2 + 1e-9) wireSection_ = begin[index];
    return;
  }
  const game::PartType* type = game::findPartType(placeType_);
  if (tool_ != Tool::Place || type == nullptr || type->params.empty()) return;
  const game::ParamDef& def = type->params.front();
  setPlaceParam(def.key, placeParams().at(std::string(def.key)) + direction * def.step);
}

bool Editor::setPartParam(int partId, std::string_view key, double value) {
  game::Solution candidate = solution_;
  for (game::PlacedPart& p : candidate.parts) {
    if (p.id != partId) continue;
    const game::PartType* type = game::findPartType(p.type);
    const game::ParamDef* def = type == nullptr ? nullptr : game::findParam(*type, key);
    if (def == nullptr) return false;
    p.params[std::string(key)] = game::snapParam(*def, game::paramRange(*type, *def, level_), value);
    return tryCommit(candidate);
  }
  errors_ = {"części poziomu nie można zmieniać"};
  return false;
}

void Editor::selectWireTool() {
  cancel();
  tool_ = Tool::Wire;
}

void Editor::selectTraceTool() {
  cancel();
  if (level_.board) tool_ = Tool::Trace;
}

void Editor::setTraceWidth(double mm) {
  const auto* begin = std::begin(game::kTraceWidthsMm);
  const auto* end = std::end(game::kTraceWidthsMm);
  traceWidth_ = *std::min_element(begin, end, [&](double a, double b) { return std::abs(a - mm) < std::abs(b - mm); });
}

bool Editor::setTraceWidthOf(int traceId, double mm) {
  game::Solution candidate = solution_;
  for (game::Trace& t : candidate.traces) {
    if (t.id != traceId) continue;
    const double keep = traceWidth_;
    setTraceWidth(mm);
    t.widthMm = traceWidth_;
    traceWidth_ = keep;
    return tryCommit(candidate);
  }
  return false;
}

namespace {

// Słowa z tekstu bez polskich znaków i wielkich liter.
std::vector<std::string> searchWords(std::string_view text) {
  std::vector<std::string> words;
  std::string current;
  for (char c : game::foldPolish(text)) {
    if (c == ' ' || c == '\t') {
      if (!current.empty()) words.push_back(std::move(current));
      current.clear();
    } else {
      current += c;
    }
  }
  if (!current.empty()) words.push_back(std::move(current));
  return words;
}

bool matchesAll(const std::vector<std::string>& words, const std::string& haystack) {
  return std::all_of(words.begin(), words.end(),
                     [&](const std::string& w) { return haystack.find(w) != std::string::npos; });
}

const std::string kWireHaystack = "przewod kabel drut polaczenie";  // bez polskich znaków, jak foldPolish
const std::string kTraceHaystack = "sciezka miedziana miedz pcb plytka przewod polaczenie";

}  // namespace

void Editor::setSearch(std::string text) { search_ = std::move(text); }

std::vector<PaletteItem> Editor::paletteRows() const {
  std::vector<PaletteItem> items;
  if (level_.sandbox) {  // piaskownica: katalog elektryczny, bez limitów
    for (const game::PartType& type : game::allPartTypes()) {
      // zworka ma sens tylko na płytce PCB
      if (type.category == game::PartCategory::Electric && type.inPalette &&
          (type.kind != game::PartKind::Jumper || level_.board)) {
        items.push_back({PaletteItem::Kind::Part, std::string(type.id), true, type.group});
      }
    }
  } else {
    for (const auto& [typeId, limit] : level_.inventory) {
      const game::PartType* type = game::findPartType(typeId);
      if (type == nullptr || type->category != game::PartCategory::Electric || !type->inPalette) continue;  // bez mechaniki
      items.push_back({PaletteItem::Kind::Part, typeId, remaining(typeId) > 0, type->group});
    }
  }
  items.push_back({level_.board ? PaletteItem::Kind::Trace : PaletteItem::Kind::Wire, {}, true, game::PartGroup::Conduct});
  const std::vector<std::string> words = searchWords(search_);
  if (!words.empty()) {
    std::erase_if(items, [&](const PaletteItem& item) {
      if (item.kind == PaletteItem::Kind::Wire) return !matchesAll(words, kWireHaystack);
      if (item.kind == PaletteItem::Kind::Trace) return !matchesAll(words, kTraceHaystack);
      const game::PartType* type = game::findPartType(item.typeId);
      return type == nullptr || !game::partMatchesSearch(*type, search_);
    });
  }
  // grupy w kolejności panelu; w grupie przewód pierwszy, części w kolejności katalogu (sort stabilny)
  std::stable_sort(items.begin(), items.end(), [](const PaletteItem& a, const PaletteItem& b) {
    if (a.group != b.group) return a.group < b.group;
    return a.kind != PaletteItem::Kind::Part && b.kind == PaletteItem::Kind::Part;
  });
  return items;
}

std::vector<PaletteItem> Editor::paletteItems() const {
  std::vector<PaletteItem> items = paletteRows();
  if (search_.find_first_not_of(" 	") == std::string::npos) {  // bez wyszukiwania zwinięte grupy są ukryte
    std::erase_if(items, [&](const PaletteItem& i) { return collapsed_.count(std::string(game::groupId(i.group))) > 0; });
  }
  return items;
}

bool Editor::selectPaletteItem(size_t index) {
  const std::vector<PaletteItem> items = paletteItems();
  if (index >= items.size() || !items[index].enabled) return false;
  switch (items[index].kind) {
    case PaletteItem::Kind::Part: selectPartType(items[index].typeId); break;
    case PaletteItem::Kind::Wire: selectWireTool(); break;
    case PaletteItem::Kind::Trace: selectTraceTool(); break;
  }
  return true;
}

bool Editor::setPartLayer(int partId, int layer) {
  game::Solution candidate = solution_;
  for (game::PlacedPart& p : candidate.parts) {
    if (p.id != partId) continue;
    p.layer = layer;
    return tryCommit(candidate);
  }
  errors_ = {"części poziomu nie można zmieniać"};
  return false;
}

void Editor::cancel() {
  wireDraft_.clear();
  wireStart_.reset();
  traceDraft_.clear();
  errors_.clear();
  tool_ = Tool::Select;
  placeType_.clear();
}

void Editor::mouseMove(Vec2 world) { cursor_ = world; }

game::Snap Editor::ghostSnapAt(const game::PlacedPart& part) const {
  if (level_.board) {  // płytka: część stoi w najbliższym otworze (kursor poza płytką, przy jej brzegu)
    const game::Board& b = *level_.board;
    const Vec2 rel = (cursor_ - game::holeWorldPos(level_, {0, 0})) * (1.f / game::holePitch(level_));
    const game::Hole h{std::clamp(static_cast<int>(std::lround(rel.x)), 0, b.w - 1),
                       std::clamp(static_cast<int>(std::lround(rel.y)), 0, b.h - 1)};
    return {game::holeWorldPos(level_, h), game::SnapKind::Grid};
  }
  return game::snapPlacement(part, cursor_, game::allParts(level_, solution_));
}

std::optional<game::PlacedPart> Editor::ghost() const {
  if (tool_ != Tool::Place || (level_.board && bottomView_)) return std::nullopt;
  game::PlacedPart part{nextPartId(), placeType_, {}, ghostRotation_};
  part.params = placeParams();
  part.pos = ghostSnapAt(part).pos;
  return part;
}

game::SnapKind Editor::ghostSnap() const {
  const auto g = tool_ == Tool::Place ? ghost() : std::nullopt;
  return g ? ghostSnapAt(*g).kind : game::SnapKind::Grid;
}

bool Editor::ghostValid() const {
  const auto g = ghost();
  if (!g) return false;
  game::Solution candidate = solution_;
  candidate.parts.push_back(*g);
  return game::validate(level_, candidate).size() <= game::validate(level_, solution_).size();
}

int Editor::remaining(std::string_view typeId) const {
  const auto it = level_.inventory.find(std::string(typeId));
  const int limit = it == level_.inventory.end() ? 0 : it->second;
  const auto used = std::count_if(solution_.parts.begin(), solution_.parts.end(),
                                  [&](const game::PlacedPart& p) { return p.type == typeId; });
  return limit - static_cast<int>(used);
}

double Editor::remainingWireM() const {
  double used = 0.0;
  for (const game::WireDef& w : solution_.wires) used += game::wireLength(w);
  return level_.wireBudgetM - used;
}

const game::PlacedPart* Editor::findPart(int id) const {
  for (PartList list : {PartList{&solution_.parts}, PartList{&level_.fixedParts}}) {
    for (const game::PlacedPart& p : *list) {
      if (p.id == id) return &p;
    }
  }
  return nullptr;
}

std::optional<int> Editor::partAt(Vec2 world) const {
  if (level_.board && bottomView_) return std::nullopt;  // od spodu widać tylko ścieżki i luty
  for (PartList list : {PartList{&solution_.parts}, PartList{&level_.fixedParts}}) {
    for (auto it = list->rbegin(); it != list->rend(); ++it) {  // ostatnio postawione na wierzchu
      const bool hit = level_.board ? [&] {
        const game::BodyBox box = game::partBox(level_, *it);
        return std::abs(world.x - box.center.x) <= box.half.x && std::abs(world.y - box.center.y) <= box.half.y;
      }()
                                    : game::partContains(*it, world);
      if (hit) return it->id;
    }
  }
  return std::nullopt;
}

std::optional<int> Editor::wireAt(Vec2 world) const {
  for (const game::WireDef& w : solution_.wires) {
    for (size_t i = 1; i < w.path.size(); ++i) {
      if (distanceToSegment(world, w.path[i - 1], w.path[i]) <= kWireHitDistance) return w.id;
    }
  }
  return std::nullopt;
}

std::optional<int> Editor::traceAt(Vec2 world) const {
  const auto hole = game::holeAt(level_, world);
  if (!hole) return std::nullopt;
  for (const game::Trace& t : solution_.traces) {
    if (std::find(t.cells.begin(), t.cells.end(), *hole) != t.cells.end()) return t.id;
  }
  return std::nullopt;
}

std::optional<int> Editor::jointAt(Vec2 world) const {
  for (const game::Joint* j : jointsOf(level_, solution_)) {
    if ((j->pos - world).length() <= std::max(kJointHitRadius, kJointPickPixels * metersPerPixel_)) return j->id;
  }
  return std::nullopt;
}

std::optional<Editor::TerminalHit> Editor::terminalAt(Vec2 world) const {
  std::optional<TerminalHit> best;
  float bestDistance = kTerminalHitRadius;
  for (PartList list : {PartList{&solution_.parts}, PartList{&level_.fixedParts}}) {
    for (const game::PlacedPart& p : *list) {
      const game::PartType* t = game::findPartType(p.type);
      if (t == nullptr) continue;
      for (int i = 0; i < static_cast<int>(t->terminals.size()); ++i) {
        const Vec2 pos = game::terminalWorldPos(p, i);
        const float d = (pos - world).length();
        if (d <= bestDistance) {
          bestDistance = d;
          best = TerminalHit{p.id, i, pos};
        }
      }
    }
  }
  return best;
}

bool Editor::tryCommit(const game::Solution& candidate) {
  const std::vector<std::string> before = game::validate(level_, solution_);
  std::vector<std::string> after = game::validate(level_, candidate);
  std::vector<std::string> added;
  for (const std::string& e : after) {
    if (std::find(before.begin(), before.end(), e) == before.end()) added.push_back(e);
  }
  if (!added.empty()) {
    errors_ = added;
    return false;
  }
  errors_.clear();
  solution_ = candidate;
  return true;
}

int Editor::nextPartId() const {
  int id = 100;
  for (const game::PlacedPart& p : solution_.parts) id = std::max(id, p.id + 1);
  return id;
}

int Editor::nextWireId() const {
  int id = 200;
  for (const game::WireDef& w : solution_.wires) id = std::max(id, w.id + 1);
  return id;
}

int Editor::nextTraceId() const {
  int id = 300;
  for (const game::Trace& t : solution_.traces) id = std::max(id, t.id + 1);
  return id;
}

void Editor::click(Vec2 world) {
  cursor_ = world;
  switch (tool_) {
    case Tool::Place: {
      if (level_.board && bottomView_) {  // części stawia się od góry
        errors_ = {"części wkłada się od góry płytki — przełącz widok na „Góra”"};
        break;
      }
      game::Solution candidate = solution_;
      candidate.parts.push_back(*ghost());
      tryCommit(candidate);
      break;
    }
    case Tool::Wire:
      clickWire(world);
      break;
    case Tool::Trace:
      clickTrace(world);
      break;
    case Tool::Select: {
      selectAt(world);
      if (selectedPart_) {
        const game::PlacedPart* p = findPart(*selectedPart_);
        if (p != nullptr && p->type == "switch") toggleSwitchAt(world);
      }
      break;
    }
  }
}

void Editor::selectAt(Vec2 world) {
  errors_.clear();
  // płytka jednostronna: z góry części zasłaniają ścieżki, od spodu klik trafia tylko w ścieżki
  const auto trace = level_.board && !bottomView_ && partAt(world) ? std::nullopt : traceAt(world);
  if (trace) {
    selectedTrace_ = trace;
    selectedJoint_.reset();
    selectedPart_.reset();
    selectedWire_.reset();
    return;
  }
  selectedJoint_ = jointAt(world);  // złącze leży na częściach, ma pierwszeństwo
  selectedPart_ = selectedJoint_ ? std::nullopt : partAt(world);
  selectedWire_ = selectedPart_ || selectedJoint_ ? std::nullopt : wireAt(world);
  selectedTrace_.reset();
}

void Editor::clickTrace(Vec2 world) {
  const auto hole = game::holeAt(level_, world);
  if (!hole) {
    errors_ = {"ścieżka biegnie po otworach płytki"};
    return;
  }
  errors_.clear();
  if (traceDraft_.empty()) {
    traceDraft_ = {*hole};
    return;
  }
  const bool finish = *hole == traceDraft_.back();  // drugi klik w ten sam otwór: koniec ścieżki
  const std::vector<game::Hole> before = traceDraft_;
  if (!finish) {  // odcinek w kształcie L: najpierw poziomo, potem pionowo
    game::Hole h = traceDraft_.back();
    while (h.first != hole->first) {
      h.first += hole->first > h.first ? 1 : -1;
      traceDraft_.push_back(h);
    }
    while (h.second != hole->second) {
      h.second += hole->second > h.second ? 1 : -1;
      traceDraft_.push_back(h);
    }
  }
  // koniec na nóżce części albo na końcu innej ścieżki zamyka ścieżkę
  const bool onLeg = game::terminalHoles(level_, solution_).contains(*hole);
  const auto traces = game::allTraces(level_, solution_);
  const bool onTraceEnd = std::any_of(traces.begin(), traces.end(), [&](const game::Trace* t) {
    return !t->cells.empty() && (t->cells.front() == *hole || t->cells.back() == *hole);
  });
  if (!finish && !onLeg && !onTraceEnd) return;
  if (traceDraft_.size() < 2) {
    traceDraft_.clear();
    return;
  }
  game::Solution candidate = solution_;
  candidate.traces.push_back({nextTraceId(), traceDraft_, traceWidth_});
  if (tryCommit(candidate)) {
    traceDraft_.clear();
  } else {
    traceDraft_ = before;  // odrzucony odcinek znika, reszta szkicu zostaje
  }
}

void Editor::clickWire(Vec2 world) {
  const auto terminal = terminalAt(world);
  if (!wireStart_) {
    if (!terminal) {
      errors_ = {"przewód zaczyna się na zacisku części"};
      return;
    }
    errors_.clear();
    wireStart_ = terminal;
    wireDraft_ = {terminal->pos};
    return;
  }
  if (!terminal) {
    wireDraft_.push_back(snapToGrid(world));
    return;
  }
  if (terminal->partId == wireStart_->partId && terminal->terminal == wireStart_->terminal) return;
  game::Solution candidate = solution_;
  game::WireDef wire{nextWireId(), {wireStart_->partId, wireStart_->terminal},
                     {terminal->partId, terminal->terminal}, wireDraft_, wireSection_};
  wire.path.push_back(terminal->pos);
  candidate.wires.push_back(wire);
  if (tryCommit(candidate)) {
    wireDraft_.clear();
    wireStart_.reset();
  }
}

void Editor::rotate() {
  if (tool_ == Tool::Place) {
    ghostRotation_ = (ghostRotation_ + 1) % 4;
    return;
  }
  if (!selectedPart_) return;
  game::Solution candidate = solution_;
  for (game::PlacedPart& p : candidate.parts) {
    if (p.id != *selectedPart_) continue;
    const game::PartType* type = game::findPartType(p.type);
    if (type != nullptr && type->kind == game::PartKind::Beam) return;  // belka ma kąt w angle_deg, R jej nie obraca
    p.rotationQuarter = (p.rotationQuarter + 1) % 4;
    // przewody tej części idą za jej zaciskami (uszkodzone przewody z pliku pomijamy)
    const int terminals = type ? static_cast<int>(type->terminals.size()) : 0;
    const auto valid = [&](int t) { return t >= 0 && t < terminals; };
    for (game::WireDef& w : candidate.wires) {
      if (w.path.empty()) continue;
      if (w.a.partId == p.id && valid(w.a.terminal)) w.path.front() = game::terminalWorldPos(p, w.a.terminal);
      if (w.b.partId == p.id && valid(w.b.terminal)) w.path.back() = game::terminalWorldPos(p, w.b.terminal);
    }
    tryCommit(candidate);
    return;
  }
}

void Editor::deleteSelected() {
  if (selectedJoint_) {
    const int id = *selectedJoint_;
    if (std::none_of(solution_.joints.begin(), solution_.joints.end(), [&](const game::Joint& j) { return j.id == id; })) {
      errors_ = {"złącza poziomu nie można usunąć"};
      return;
    }
    std::erase_if(solution_.joints, [&](const game::Joint& j) { return j.id == id; });
    selectedJoint_.reset();
    errors_.clear();
    return;
  }
  if (selectedWire_) {
    std::erase_if(solution_.wires, [&](const game::WireDef& w) { return w.id == *selectedWire_; });
    selectedWire_.reset();
    return;
  }
  if (selectedTrace_) {
    std::erase_if(solution_.traces, [&](const game::Trace& t) { return t.id == *selectedTrace_; });
    selectedTrace_.reset();
    return;
  }
  if (!selectedPart_) return;
  const int id = *selectedPart_;
  const bool own = std::any_of(solution_.parts.begin(), solution_.parts.end(),
                               [&](const game::PlacedPart& p) { return p.id == id; });
  if (!own) {
    errors_ = {"części poziomu nie można usunąć"};
    return;
  }
  std::erase_if(solution_.parts, [&](const game::PlacedPart& p) { return p.id == id; });
  std::erase_if(solution_.wires, [&](const game::WireDef& w) { return w.a.partId == id || w.b.partId == id; });
  // złącza tracą tę część; złącze bez dwóch elementów (części albo części i terenu) znika
  for (game::Joint& j : solution_.joints) std::erase(j.parts, id);
  std::erase_if(solution_.joints, [](const game::Joint& j) { return j.parts.size() + (j.anchored ? 1 : 0) < 2; });
  selectedPart_.reset();
  errors_.clear();
}

void Editor::toggleSwitchAt(Vec2 world) {
  for (game::PlacedPart& p : solution_.parts) {
    if (p.type == "switch" && game::partContains(p, world)) {
      p.closed = !p.closed;
      return;
    }
  }
}

}  // namespace app

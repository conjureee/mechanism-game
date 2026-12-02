// Nakładki nad sceną: podświetlenia, znaczniki pomiaru, wybór sond.

#include "app/App.h"
#include "app/AppDetail.h"

#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include "core/Format.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "game/Runner.h"
#include "game/Snap.h"
#include "game/Validate.h"
#include "render/GlLoader.h"
#include "render/SceneRenderer.h"
#include "render/Visuals.h"
#include "ui/Panels.h"
#include "ui/Plots.h"
#include "ui/Theme.h"

namespace app {

using namespace detail;

void App::drawGrid() {
  render::drawBackdrop(renderer_, camera_, kBackground);
  const Vec2 a = camera_.screenToWorld({0.f, camera_.viewportPx.y});
  const Vec2 b = camera_.screenToWorld({camera_.viewportPx.x, 0.f});
  const Vec2 lo{std::min(a.x, b.x), std::min(a.y, b.y)}, hi{std::max(a.x, b.x), std::max(a.y, b.y)};  // lustro płytki
  const float px = 1.f / camera_.pixelsPerMeter;
  const auto lines = [&](float step, render::Color color) {
    for (float x = std::floor(lo.x / step) * step; x <= hi.x; x += step) {
      renderer_.box({x, (lo.y + hi.y) * 0.5f}, {px * 0.5f, (hi.y - lo.y) * 0.5f}, 0.f, color);
    }
    for (float y = std::floor(lo.y / step) * step; y <= hi.y; y += step) {
      renderer_.box({(lo.x + hi.x) * 0.5f, y}, {(hi.x - lo.x) * 0.5f, px * 0.5f}, 0.f, color);
    }
  };
  if (camera_.pixelsPerMeter * 0.05f >= 6.f) lines(0.05f, kGridMinor);
  lines(1.f, kGridMajor);
}

void App::drawEditorOverlay() {
  if (const game::PlacedPart* p = editor_->selected() ? editor_->findPart(*editor_->selected()) : nullptr) {
    if (const game::PartType* t = game::findPartType(p->type); t != nullptr && t->kind != game::PartKind::Beam) {
      const game::BodyBox box = game::partBox(level_, *p);
      const float margin = level_.board ? 0.4f * game::holePitch(level_) : 0.015f;  // płytka: obwódka w skali oczka
      renderer_.box(box.center, box.half + Vec2{margin, margin}, 0.f, kSelection);
    }
  }
  if (editor_->selectedJoint()) {  // pierścień widoczny przy każdym przybliżeniu; samo złącze ma wymiar fizyczny
    const float pixel = 1.f / camera_.pixelsPerMeter;
    for (const game::Joint& j : game::allJoints(level_, solution_)) {
      if (j.id == *editor_->selectedJoint()) renderer_.ring(j.pos, std::max(0.02f, 10.f * pixel), 2.f * pixel, kDraft);
    }
  }
  if (editor_->selectedTrace()) {
    for (const game::Trace& t : solution_.traces) {
      if (t.id != *editor_->selectedTrace()) continue;
      for (size_t i = 1; i < t.cells.size(); ++i) {
        renderer_.line(game::holeWorldPos(level_, t.cells[i - 1]), game::holeWorldPos(level_, t.cells[i]),
                       0.6f * game::holePitch(level_), kSelection);
      }
    }
  }
  if (editor_->selectedWire()) {
    for (const game::WireDef& w : solution_.wires) {
      if (w.id != *editor_->selectedWire()) continue;
      for (size_t i = 1; i < w.path.size(); ++i) renderer_.line(w.path[i - 1], w.path[i], 0.02f, kSelection);
    }
  }
  const auto ghost = editor_->ghost();
  std::vector<const game::PlacedPart*> parts = game::allParts(level_, solution_);
  if (ghost) {  // faza zębów ducha jak w zazębieniu, do którego go przyciągnięto
    parts.push_back(&*ghost);
    const auto phases = render::gearPhases(parts);
    const auto phase = phases.find(ghost->id);
    render::drawPartGhost(renderer_, *ghost, editor_->ghostValid() ? kGhostOk : kGhostBad,
                          phase == phases.end() ? 0.f : phase->second, &level_);
  }
  // zazębienia (z duchem, widać, czy nowe koło złapie): kropka w punkcie styku
  for (const game::GearMesh& m : game::findGearMeshes(parts, game::allJoints(level_, solution_))) {
    renderer_.circle(m.contact, 0.012f, kMesh);
  }
  if (ghost && editor_->ghostSnap() == game::SnapKind::Coaxial) renderer_.circle(ghost->pos, 0.012f, kMesh);
  const std::vector<Vec2>& draft = editor_->wireDraft();
  for (size_t i = 1; i < draft.size(); ++i) renderer_.line(draft[i - 1], draft[i], 0.006f, kDraft);
  if (!draft.empty()) renderer_.line(draft.back(), snapToGrid(editor_->cursor()), 0.004f, kDraft);
  // szkic ścieżki PCB: odcinki po otworach i podgląd następnego odcinka (najpierw poziomo, potem pionowo)
  const std::vector<game::Hole>& traceDraft = editor_->traceDraft();
  const float traceWidth = 0.25f * game::holePitch(level_);
  for (size_t i = 1; i < traceDraft.size(); ++i) {
    renderer_.line(game::holeWorldPos(level_, traceDraft[i - 1]), game::holeWorldPos(level_, traceDraft[i]), traceWidth, kDraft);
  }
  if (!traceDraft.empty()) {
    if (const auto hole = game::holeAt(level_, editor_->cursor())) {
      const Vec2 from = game::holeWorldPos(level_, traceDraft.back());
      const Vec2 corner = game::holeWorldPos(level_, {hole->first, traceDraft.back().second});
      renderer_.line(from, corner, 0.5f * traceWidth, kDraft);
      renderer_.line(corner, game::holeWorldPos(level_, *hole), 0.5f * traceWidth, kDraft);
    }
    renderer_.circle(game::holeWorldPos(level_, traceDraft.front()), 0.35f * game::holePitch(level_), kDraft);
  }
}

ui::RunState App::runState() const {
  ui::RunState s;
  s.running = mode_ == Mode::Run;
  s.paused = paused_;
  s.speed = speed_;
  s.forces = showForces_;
  s.boardBottom = boardBottom_;
  s.demo = demo_;
  if (inCampaign_ && !level_.sandbox) {
    s.hints = level_.hints;
    s.hintsShown = hintsShown_;
    s.canShowSolution = failedOnce_;
    s.shownSolution = shownFamily_;
    for (const game::ReferenceSolution& r : references_) s.solutionNames.push_back(r.solution.name);
    if (shownFamily_ >= 0) s.explanation = references_[static_cast<size_t>(shownFamily_)].solution.explanation;
  }
  s.costZl = game::solutionCost(solution_);
  s.partCount = static_cast<int>(solution_.parts.size());
  if (sim_) {
    s.timeS = sim_->time();
    s.balance = game::energyLine(sim_->energy());
    s.energyJ = goal_.achieved() ? energyAtGoalJ_ : sim_->energy().sourceJ;
    s.goalAchieved = goal_.achieved();
    s.goalAtS = goal_.achievedAtS();
    s.heldS = goal_.achieved() ? level_.goal.holdSeconds : goal_.heldForS();
    s.timedOut = timedOut();
  }
  return s;
}

// W biegu klik tylko wybiera, co pokazać na wykresach; nic nie zmienia w rozwiązaniu. Wybór po bieżących pozycjach:
// najpierw sworzeń (do 3 cm), potem najbliższa część (do 12 cm od jej położenia).
void App::pickInRun(Vec2 world) {
  if (!sim_) return;
  const sim::PhysicsWorld& physics = sim_->physics();
  float best = 0.03f;
  std::optional<int> joint;
  for (const auto& [jointId, pins] : bindings_.jointPins) {
    for (const sim::PinRef& pin : pins) {
      const float d = (physics.pinPoint(pin) - world).length();
      if (d < best) {
        best = d;
        joint = jointId;
      }
    }
  }
  std::optional<int> part;
  if (!joint) {
    best = 0.12f;
    for (const std::vector<game::PlacedPart>* list : {&solution_.parts, &level_.fixedParts}) {  // też skrzynia poziomu
      for (const game::PlacedPart& p : *list) {
        const float d = (game::partPose(*sim_, bindings_, p).pos - world).length();
        if (d < best) {
          best = d;
          part = p.id;
        }
      }
    }
  }
  editor_->setSelection(part, joint);
}

void App::drawHoverReadout() {
  if (ImGui::GetIO().WantCaptureMouse) return;
  const Vec2 cursor = editor_->cursor();
  const auto pinoutAt = [&](int partId) {  // nóżki obudowy postawionej części, tylko na płytce
    const game::PlacedPart* p = editor_->findPart(partId);
    const game::PartType* t = p ? game::findPartType(p->type) : nullptr;
    return level_.board && t != nullptr ? game::pinoutText(*t) : std::string{};
  };
  // jeden podpis części (nazwa + nóżki na płytce), w budowie i w biegu dla części bez odczytu
  const auto labelPart = [&](int partId) {
    const game::PlacedPart* p = editor_->findPart(partId);
    const game::PartType* t = p ? game::findPartType(p->type) : nullptr;
    if (t == nullptr) return false;
    ui::drawPartTooltip(std::string(t->displayName), pinoutAt(partId));
    return true;
  };
  if (mode_ == Mode::Build) {  // budowa (każde narzędzie): nazwa i nóżki części pod kursorem
    if (const auto partId = editor_->partAt(cursor)) labelPart(*partId);
    return;
  }
  if (mode_ != Mode::Run || !sim_) return;
  if (showForces_) {  // sworzeń pod kursorem: siła i granica zerwania
    const sim::PhysicsWorld& physics = sim_->physics();
    constexpr float kPinGrab = 0.02f;  // m
    float best = kPinGrab;
    std::optional<sim::PinRef> hit;
    for (const auto& [jointId, pins] : bindings_.jointPins) {
      for (const sim::PinRef& pin : pins) {
        const float d = (physics.pinPoint(pin) - cursor).length();
        if (!physics.pinBroken(pin) && d < best) {
          best = d;
          hit = pin;
        }
      }
    }
    if (hit) {
      ui::drawPinTooltip(physics.pinForce(*hit), physics.pinLimit(*hit));
      return;
    }
    for (const game::TorqueArrow& t : game::torqueArrows(*sim_, bindings_, level_, solution_)) {  // łuk momentu silnika
      if (std::abs((cursor - t.at).length() - render::torqueArrowRadius(t.newtonMeters)) < 0.02f) {
        ui::drawTorqueTooltip(t.newtonMeters);
        return;
      }
    }
  }
  if (const auto partId = editor_->partAt(cursor)) {
    const auto it = bindings_.components.find(*partId);
    const game::PlacedPart* p = editor_->findPart(*partId);
    const game::PartType* t = p ? game::findPartType(p->type) : nullptr;
    if (it != bindings_.components.end() && t != nullptr && t->kind == game::PartKind::Radio) {
      // energia wejścia z przyrostu temperatury (impuls ms ≪ stygnięcie 0,5 s), po spaleniu co najmniej próg
      const game::RadioModel m = game::radioModel(*t, *p);
      const double heatJPerK = m.criticalJ / (game::kRadioMaxTempK - celsiusToKelvin(20.0));
      const sim::Readout ro = sim_->readout(it->second);
      double absorbed = std::max(0.0, ro.temperatureK - celsiusToKelvin(level_.ambientC)) * heatJPerK;
      if (ro.broken) absorbed = std::max(absorbed, m.criticalJ);
      ui::drawRadioTooltip(std::string(t->displayName), absorbed * 1e6, m.criticalJ * 1e6, ro.broken, t->description);
      return;
    }
    if (it != bindings_.components.end() && t != nullptr) {
      ui::ReadoutKind kind = ui::ReadoutKind::Switch;
      switch (t->kind) {
        case game::PartKind::Battery: kind = ui::ReadoutKind::Battery; break;
        case game::PartKind::Motor: kind = ui::ReadoutKind::Motor; break;
        case game::PartKind::Resistor: kind = ui::ReadoutKind::Resistor; break;
        case game::PartKind::Lamp:
        case game::PartKind::Led: kind = ui::ReadoutKind::Light; break;
        case game::PartKind::Capacitor: kind = ui::ReadoutKind::Capacitor; break;
        case game::PartKind::Diode: kind = ui::ReadoutKind::Diode; break;
        case game::PartKind::Bjt: kind = ui::ReadoutKind::Bjt; break;
        case game::PartKind::Mosfet: kind = ui::ReadoutKind::Mosfet; break;
        case game::PartKind::OpAmp: kind = ui::ReadoutKind::OpAmp; break;
        case game::PartKind::Regulator: kind = ui::ReadoutKind::Regulator; break;
        case game::PartKind::Inductor:
        case game::PartKind::Transformer:
        case game::PartKind::Fuse:
        case game::PartKind::Bridge:
        case game::PartKind::AcSource:
        case game::PartKind::WeldContact:
        case game::PartKind::Radio: kind = ui::ReadoutKind::Resistor; break;
        case game::PartKind::DcSupply: kind = ui::ReadoutKind::Supply; break;
        default: break;
      }
      std::string title(t->displayName);
      if (t->kind == game::PartKind::DcSupply && p != nullptr) {  // „Zasilacz 12 V DC / 3 A”
        title += " / " + formatDecimal(game::paramValue(*t, *p, "limit"), 0) + " A";
      }
      ui::drawReadoutTooltip(title, kind, sim_->readout(it->second), t->description, pinoutAt(*partId));
      return;
    }
    if (labelPart(*partId)) return;  // część mechaniczna: sama nazwa
  }
  if (const auto wireId = editor_->wireAt(cursor)) {
    const auto it = bindings_.wires.find(*wireId);
    if (it != bindings_.wires.end()) {
      ui::drawReadoutTooltip("Przewód", ui::ReadoutKind::Wire, sim_->readout(it->second));
    }
  }
  if (const auto traceId = editor_->traceAt(cursor)) {
    const auto it = bindings_.traces.find(*traceId);
    if (it != bindings_.traces.end()) {
      ui::drawReadoutTooltip("Ścieżka miedziana", ui::ReadoutKind::Wire, sim_->readout(it->second));
    }
  }
}

}  // namespace app

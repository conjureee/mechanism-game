// Poradnik: żywe obwody kart, suwaki i pomiary.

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

// --- Poradnik ---

void App::enterGuide() {
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  inCampaign_ = false;
  demo_ = false;
  mode_ = Mode::Guide;
  const std::vector<std::string> parts = game::guideParts();
  openGuidePart(!guideType_.empty() ? guideType_ : parts.front());
}

void App::openGuidePart(const std::string& typeId) {
  if (game::findGuideCard(typeId) == nullptr) return;
  guideType_ = typeId;
  guideIndex_ = game::guideCircuit(typeId).slider.initial;
  restartGuide();
  fitGuideCamera();
}

void App::setGuideSlider(int index) {
  const game::GuideCircuit& c = game::guideCircuit(guideType_);
  const size_t clamped = static_cast<size_t>(std::clamp(index, 0, static_cast<int>(c.slider.values.size()) - 1));
  if (clamped == guideIndex_) return;
  guideIndex_ = clamped;
  restartGuide();  // obwód od nowa z nową wartością (np. ładowanie kondensatora od zera)
}

void App::restartGuide() {
  const game::GuideCircuit& c = game::guideCircuit(guideType_);
  level_ = c.level;
  solution_ = game::guideSolution(c, guideIndex_);
  editor_ = std::make_unique<Editor>(level_, solution_);
  bindings_ = {};
  goal_ = {};
  paused_ = false;
  accumulator_ = 0;
  startErrors_.clear();
  sim_ = game::buildSimulation(level_, solution_, bindings_);
  game::applyGuideRuntime(c, guideIndex_, *sim_, bindings_);
  effects_.reset();
  guideReading_.clear();
  guideHistory_.clear();
  guideSteps_ = 0;
}

void App::stepGuide(double frameSeconds) {
  if (mode_ != Mode::Guide || !sim_) return;
  const game::GuideCircuit& c = game::guideCircuit(guideType_);
  const int steps = game::stepsForFrame(accumulator_, frameSeconds, game::SimSpeed::Full, sim::kStepDt, kMaxStepsPerFrame);
  for (int i = 0; i < steps; ++i) {
    sim_->step();
    const double v = game::guideMeasure(c.meter, *sim_, bindings_);
    guideReading_.push(c.meter, sim_->time(), v);
    if (guideSteps_++ % 4 == 0) guideHistory_.push(sim_->time(), v);
  }
}

// Obwód na prawo od listy i karty, cały stół obwodu w kadrze.
void App::fitGuideCamera() {
  camera_.limits.reset();
  const float w = camera_.viewportPx.x, h = camera_.viewportPx.y;
  float left = ui::guidePanelsRight() * pixelScale_;
  if (w - left < 0.3f * w) left = 0.f;
  const float freeWidth = w - left;
  const game::Zone view = level_.bounds;
  camera_.pixelsPerMeter = 0.92f * std::min(freeWidth / (2.f * view.half.x), h / (2.f * view.half.y));
  camera_.center = view.center - Vec2{(left + freeWidth * 0.5f - w * 0.5f) / camera_.pixelsPerMeter, 0.f};
  camera_.insetLeftPx = left;
  camera_.insetRightPx = 0.f;
  cameraMovedByUser_ = false;
}

void App::drawGuideUi() {
  const game::GuideCircuit& c = game::guideCircuit(guideType_);
  const game::GuideCard& card = *game::findGuideCard(guideType_);
  const game::PartType& type = *game::findPartType(guideType_);
  ui::GuideView v;
  v.parts = game::guideParts(guideSearch_);
  v.selected = guideType_;
  v.search = guideSearch_;
  v.text = card.text;
  v.formula = card.formula;
  v.formulaNote = card.formulaNote;
  v.caption = c.caption;
  v.pinout = game::pinoutText(type);

  // rysunek obudowy: część sama na małej płytce (ten sam rysunek co na poziomach z płytką); bez obudowy, część
  // w zwykłej skali. Nóżki podpisane nazwami zacisków.
  game::Level pic;
  pic.id = "poradnik_obudowa_" + guideType_;
  pic.sandbox = true;
  game::Solution picSolution{pic.id};
  game::PlacedPart part{100, guideType_, {}};
  std::vector<std::pair<Vec2, std::string>> pins;
  if (type.package) {
    const float pitch = static_cast<float>(game::kHolePitchM);
    // wysoki korpus nad nóżkami (silnik w puszce): wyższa płytka i nóżki niżej, żeby cały korpus był na płytce
    const float reach = (std::abs(type.package->bodyCenter.y) + type.package->bodyHalf.y) / pitch;
    const bool tall = reach > 4.f;
    const int rows = tall ? static_cast<int>(std::ceil(reach)) + 5 : 11;
    pic.board = game::Board{game::kHolePitchM, 15, rows};
    pic.bounds = {{0.f, 0.f}, {8.f * pitch, (0.5f * rows + 0.5f) * pitch}};
    part.pos = game::holeWorldPos(pic, {7, tall ? 2 : 5});
    for (const game::PinHole& ph : game::pinHoles(pic, part)) {
      if (!ph.hole) continue;
      const std::string label = ph.terminal >= 0 && ph.terminal < static_cast<int>(type.terminals.size())
                                    ? std::string(type.terminals[static_cast<size_t>(ph.terminal)].name)
                                    : std::to_string(ph.pin + 1);
      pins.emplace_back(game::holeWorldPos(pic, *ph.hole), label);
    }
  } else {
    pic.bounds = {{0.f, 0.f}, type.footprintHalf + Vec2{0.03f, 0.03f}};
    for (size_t t = 0; t < type.terminals.size(); ++t) {
      pins.emplace_back(game::terminalWorldPos(part, static_cast<int>(t)), std::string(type.terminals[t].name));
    }
  }
  picSolution.parts = {part};
  constexpr int kPicW = 1200, kPicH = 600;
  v.picture = thumbnails_.texture(pic.id, pic, renderer_, kPicW, kPicH, &picSolution);
  const game::Zone frame = render::thumbnailFrame(pic, &picSolution);  // ten sam kadr co w LevelThumbnails
  const float ppm = 0.96f * std::min(kPicW / (2.f * frame.half.x), kPicH / (2.f * frame.half.y));
  const float halfW = 0.5f * kPicW / ppm, halfH = 0.5f * kPicH / ppm;
  // zbliżenie: wycinek 2:1 wokół korpusu z nóżkami i marginesem na podpisy
  const game::BodyBox body = game::partBox(pic, part);
  Vec2 lo = body.center - body.half, hi = body.center + body.half;
  for (const auto& [at, label] : pins) {
    lo = {std::min(lo.x, at.x), std::min(lo.y, at.y)};
    hi = {std::max(hi.x, at.x), std::max(hi.y, at.y)};
  }
  const bool tallBody = type.package && (std::abs(type.package->bodyCenter.y) + type.package->bodyHalf.y) >
                                            4.f * static_cast<float>(game::kHolePitchM);
  const float margin = type.package ? (tallBody ? 2.2f : 1.2f) * static_cast<float>(game::kHolePitchM) : 0.015f;
  Vec2 cropHalf = (hi - lo) * 0.5f + Vec2{margin, margin};
  cropHalf = {std::max(cropHalf.x, 2.f * cropHalf.y), std::max(cropHalf.y, 0.5f * cropHalf.x)};
  cropHalf = {std::min(cropHalf.x, halfW), std::min(cropHalf.y, halfH)};
  const Vec2 cropCenter = (lo + hi) * 0.5f;
  const auto fx = [&](float x) { return (x - (frame.center.x - halfW)) / (2.f * halfW); };
  const auto fy = [&](float y) { return ((frame.center.y + halfH) - y) / (2.f * halfH); };
  v.uv0x = fx(cropCenter.x - cropHalf.x);
  v.uv1x = fx(cropCenter.x + cropHalf.x);
  v.uv0y = fy(cropCenter.y + cropHalf.y);
  v.uv1y = fy(cropCenter.y - cropHalf.y);
  v.pictureAspect = cropHalf.x / cropHalf.y;
  for (const auto& [at, label] : pins) {
    v.pins.push_back({(fx(at.x) - v.uv0x) / (v.uv1x - v.uv0x), (fy(at.y) - v.uv0y) / (v.uv1y - v.uv0y), label});
  }

  v.sliderLabel = c.slider.label;
  v.sliderTexts = c.slider.texts;
  v.sliderIndex = static_cast<int>(guideIndex_);
  v.meterLabel = c.meter.label;
  v.meterText = game::guideMeasureText(c.meter, guideReading_.shown());
  if (sim_) {
    for (const game::PlacedPart& p : solution_.parts) {
      const auto it = bindings_.components.find(p.id);
      if (it != bindings_.components.end() && sim_->readout(it->second).broken) {
        v.burnt = std::string(game::findPartType(p.type)->displayName);
        break;
      }
    }
  }
  if (c.plot) {
    v.plot = &guideHistory_;
    v.plotUnit = "V";
  }
  const ui::GuideAction a = ui::drawGuide(v);
  if (a.search) guideSearch_ = *a.search;
  if (a.open) openGuidePart(*a.open);
  if (a.slider) setGuideSlider(*a.slider);
  if (a.back) {
    sim_.reset();
    mode_ = Mode::Menu;
  }
}

void App::enterDemoSelect() {
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  editor_->cancel();
  demos_ = game::listDemos(kAssets);
  demoCache_.clear();
  mode_ = Mode::DemoSelect;
}

void App::openDemo(size_t index) {
  if (index >= demos_.size()) return;
  if (mode_ == Mode::Run) stopRun();
  const std::string& id = demos_[index].id;
  try {
    level_ = game::loadLevel(game::demoLevelPath(kAssets, id));
    solution_ = game::loadSolution(game::demoSolutionPath(kAssets, id));
  } catch (const game::LoadError& e) {
    std::printf("Błąd: %s\n", e.what());
    return;
  }
  // pokaz się ogląda, bez palety i narzędzi budowy; po zatrzymaniu wolno tylko zmienić grawitację
  editor_ = std::make_unique<Editor>(level_, solution_);
  inCampaign_ = false;
  demo_ = true;
  startErrors_.clear();
  cameraMovedByUser_ = false;
  fitCameraToLevel();
  mode_ = Mode::Build;
  startRun();  // jedno kliknięcie: scena od razu w ruchu
}

std::vector<ui::LevelCard> App::demoCards() {
  if (demoCache_.size() != demos_.size()) {  // sceny wczytujemy raz na wejście w Pokazy
    demoCache_.clear();
    for (const game::DemoInfo& d : demos_) {
      try {
        demoCache_.emplace_back(game::loadLevel(game::demoLevelPath(kAssets, d.id)),
                                game::loadSolution(game::demoSolutionPath(kAssets, d.id)));
      } catch (const game::LoadError&) {
        demoCache_.emplace_back();  // bez miniatury; otwarcie pokaże błąd
      }
    }
  }
  std::vector<ui::LevelCard> cards;
  for (size_t i = 0; i < demos_.size(); ++i) {
    ui::LevelCard c;
    c.id = demos_[i].id;
    c.name = demos_[i].name;
    c.description = ui::demoCardDescription(demos_[i].watchFor, demos_[i].enginePreview);
    const auto& [level, solution] = demoCache_[i];
    if (level.bounds.half.x > 0.f) c.texture = thumbnails_.texture("demo/" + c.id, level, renderer_, 640, 400, &solution);
    cards.push_back(c);
  }
  return cards;
}

}  // namespace app

// Okno gry: pętla klatek, układ widoku, przełączanie ekranów i biegu.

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

App::App(Options opt) : opt_(std::move(opt)) {}

App::~App() { shutdown(); }

bool App::init() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    std::printf("SDL_Init: %s\n", SDL_GetError());
    return false;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  // pełny ekran bez ramki w rozdzielczości pulpitu; F11 przełącza na okno
  window_ = SDL_CreateWindow(ui::kGameTitle, 1600, 900, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN);
  if (window_ == nullptr) {
    std::printf("SDL_CreateWindow: %s\n", SDL_GetError());
    return false;
  }
  gl_ = SDL_GL_CreateContext(window_);
  if (gl_ == nullptr || !render::loadGl()) {
    std::printf("OpenGL 3.3: %s\n", SDL_GetError());
    return false;
  }
  SDL_GL_SetSwapInterval(1);
  if (!renderer_.init()) return false;

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ui::applyTheme(ImGui::GetStyle());
  baseStyle_ = ImGui::GetStyle();
  ImGui::GetIO().IniFilename = nullptr;
  const char* font = "C:\\Windows\\Fonts\\segoeui.ttf";  // polskie znaki
  if (std::filesystem::exists(font)) ImGui::GetIO().Fonts->AddFontFromFileTTF(font, 18.f);
  // tytuły ekranów menu: Segoe UI Light i Semibold (rozmiar podawany przy PushFont)
  const auto extraFont = [](const char* path) {
    return std::filesystem::exists(path) ? ImGui::GetIO().Fonts->AddFontFromFileTTF(path, 18.f) : nullptr;
  };
  ui::setFonts(extraFont("C:\\Windows\\Fonts\\segoeuil.ttf"), extraFont("C:\\Windows\\Fonts\\seguisb.ttf"));
  ImGui_ImplSDL3_InitForOpenGL(window_, gl_);
  ImGui_ImplOpenGL3_Init("#version 330");
  return true;
}

void App::shutdown() {
  if (gl_ != nullptr) thumbnails_.clear();  // tekstury usuwamy, póki kontekst GL istnieje
  if (ImGui::GetCurrentContext() != nullptr) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
  }
  if (gl_ != nullptr) SDL_GL_DestroyContext(gl_);
  if (window_ != nullptr) SDL_DestroyWindow(window_);
  gl_ = nullptr;
  window_ = nullptr;
  SDL_Quit();
}

// Poziom mieści się w wolnym polu między lewymi i prawymi panelami, żeby żaden panel go nie zasłaniał.
void App::fitCameraToLevel() {
  camera_.limits.reset();
  if (level_.board) {  // płytka z marginesem (z częściami na brzegu, np. złączem zasilania), widok jej nie opuszcza
    const float pitch = game::holePitch(level_);
    const Vec2 boardHalf{0.5f * static_cast<float>(level_.board->w + 1) * pitch,
                         0.5f * static_cast<float>(level_.board->h + 1) * pitch};
    Vec2 lo = level_.bounds.center - boardHalf, hi = level_.bounds.center + boardHalf;
    for (const game::PlacedPart* p : game::allParts(level_, solution_)) {
      if (game::findPartType(p->type) == nullptr) continue;
      const game::BodyBox box = game::partBox(level_, *p);
      lo = {std::min(lo.x, box.center.x - box.half.x), std::min(lo.y, box.center.y - box.half.y)};
      hi = {std::max(hi.x, box.center.x + box.half.x), std::max(hi.y, box.center.y + box.half.y)};
    }
    const Vec2 margin{4.f * pitch, 4.f * pitch};
    camera_.limits = render::CameraLimits{lo - margin, hi + margin};
  }
  const float w = camera_.viewportPx.x, h = camera_.viewportPx.y;
  float left = ui::leftPanelSpace() * pixelScale_, right = ui::rightPanelSpace() * pixelScale_;
  if (w - left - right < 0.4f * w) left = right = 0.f;  // za wąsko na panele po bokach
  const float freeWidth = w - left - right;
  game::Zone view = level_.bounds;
  if (level_.sandbox && level_.board && !demo_ && camera_.limits) {
    // sandbox na płytce, cała płytka (z marginesem i złączem) w kadrze; ten sam prostokąt co granica widoku
    view = {(camera_.limits->min + camera_.limits->max) * 0.5f, (camera_.limits->max - camera_.limits->min) * 0.5f};
  } else if (level_.board) {
    // płytka domyślnie przybliżona, kadr obejmuje części i cel z marginesem kilku oczek (co najmniej
    // 24 × 14 oczek), nie całą płytkę; oddalić można do granic płytki (limits)
    const float pitch = game::holePitch(level_);
    bool any = false;
    Vec2 lo{}, hi{};
    const auto grow = [&](Vec2 a, Vec2 b) {
      lo = any ? Vec2{std::min(lo.x, a.x), std::min(lo.y, a.y)} : a;
      hi = any ? Vec2{std::max(hi.x, b.x), std::max(hi.y, b.y)} : b;
      any = true;
    };
    for (const game::PlacedPart* p : game::allParts(level_, solution_)) {
      if (game::findPartType(p->type) == nullptr) continue;
      const game::BodyBox box = game::partBox(level_, *p);  // korpus w prawdziwych wymiarach
      grow(box.center - box.half, box.center + box.half + Vec2{0.f, 2.f * pitch});
    }
    for (const game::LightGoal& g : level_.goal.lights) {
      for (const game::PlacedPart& p : level_.fixedParts) {
        if (p.id == g.partId) grow(p.pos - Vec2{3.5f * pitch, 3.5f * pitch}, p.pos + Vec2{3.5f * pitch, 3.5f * pitch});
      }
    }
    if (!any) grow(level_.bounds.center, level_.bounds.center);
    const Vec2 c = (lo + hi) * 0.5f;
    const Vec2 half{std::max(0.5f * (hi.x - lo.x) + 1.5f * pitch, 10.f * pitch),
                    std::max(0.5f * (hi.y - lo.y) + 1.5f * pitch, 6.f * pitch)};
    view = {c, half};
  }
  camera_.pixelsPerMeter = 0.95f * std::min(freeWidth / (2.f * view.half.x), h / (2.f * view.half.y));
  if (level_.board && !level_.sandbox) {
    // czytelna skala, między panelami najwyżej kBoardHolesAcross oczek w poziomie, ale kadr zawsze
    // obejmuje części poziomu (złącze zasilania, cel) z marginesem 2 oczek
    constexpr float kBoardHolesAcross = 22.f;
    const float pitch = game::holePitch(level_);
    bool anyFixed = false;
    Vec2 flo{}, fhi{};
    for (const game::PlacedPart& p : level_.fixedParts) {
      if (game::findPartType(p.type) == nullptr) continue;
      const game::BodyBox box = game::partBox(level_, p);
      const Vec2 a = box.center - box.half - Vec2{2.f * pitch, 2.f * pitch}, b = box.center + box.half + Vec2{2.f * pitch, 2.f * pitch};
      flo = anyFixed ? Vec2{std::min(flo.x, a.x), std::min(flo.y, a.y)} : a;
      fhi = anyFixed ? Vec2{std::max(fhi.x, b.x), std::max(fhi.y, b.y)} : b;
      anyFixed = true;
    }
    // pokaz: kadr obejmuje cały układ (nie ma palety, z której się buduje)
    float ppm = demo_ ? camera_.pixelsPerMeter : std::max(camera_.pixelsPerMeter, freeWidth / (kBoardHolesAcross * pitch));
    if (anyFixed) ppm = std::min(ppm, 0.95f * std::min(freeWidth / (fhi.x - flo.x), h / (fhi.y - flo.y)));
    camera_.pixelsPerMeter = std::max(camera_.pixelsPerMeter, ppm);
    if (anyFixed) {  // środek tak, żeby części poziomu mieściły się w polu między panelami
      const Vec2 halfFree{0.5f * freeWidth / camera_.pixelsPerMeter, 0.5f * h / camera_.pixelsPerMeter};
      const auto fit = [](float c, float lo, float hi, float half) {
        return hi - lo >= 2.f * half ? 0.5f * (lo + hi) : std::clamp(c, hi - half, lo + half);
      };
      view.center = {fit(view.center.x, flo.x, fhi.x, halfFree.x), fit(view.center.y, flo.y, fhi.y, halfFree.y)};
    }
  }
  const float freeCenterX = left + freeWidth * 0.5f;  // w pikselach ekranu
  camera_.center = view.center - Vec2{(freeCenterX - w * 0.5f) / camera_.pixelsPerMeter, 0.f};
  camera_.insetLeftPx = left;  // płytka nie chowa się pod panelami
  camera_.insetRightPx = right;
  camera_.clampToLimits();
  cameraMovedByUser_ = false;
}

void App::startRun() {
  // poziom też musi być poprawny, niepoprawny teren rzuciłby wyjątek przy budowaniu brył
  startErrors_ = game::validateLevel(level_);
  const std::vector<std::string> solutionErrors = game::validate(level_, solution_);
  startErrors_.insert(startErrors_.end(), solutionErrors.begin(), solutionErrors.end());
  if (!startErrors_.empty()) return;
  editor_->cancel();
  bindings_ = {};
  heldButton_.reset();
  sim_ = game::buildSimulation(level_, solution_, bindings_);
  // pokaz zaznacza swoją część, więc wykres od razu pokazuje jej prąd (np. prąd rozruchowy żarówki)
  if (demo_ && level_.plotPartId) editor_->setSelection(*level_.plotPartId, std::nullopt);
  effects_.reset();
  failAt_.reset();
  history_.clear();
  goal_ = {};
  accumulator_ = 0;
  paused_ = false;
  speed_ = game::SimSpeed::Full;
  resultRecorded_ = false;
  referenceRun_ = false;
  winReport_.reset();
  variants_.clear();
  variantsFailed_ = false;
  variantChecker_.reset();
  mode_ = Mode::Run;
}

void App::stopRun() {
  sim_.reset();
  effects_.reset();
  failAt_.reset();
  bindings_ = {};
  goal_ = {};
  paused_ = false;
  winReport_.reset();
  variants_.clear();
  variantsFailed_ = false;
  variantChecker_.reset();
  mode_ = Mode::Build;
}

// --- kampania, postęp, ekrany menu ---

std::optional<size_t> App::campaignIndex() const {
  const auto it = std::find(levelIds_.begin(), levelIds_.end(), level_.id);
  if (it == levelIds_.end()) return std::nullopt;
  return static_cast<size_t>(it - levelIds_.begin());
}

void App::savePlayerSolution() {
  if (!inCampaign_) return;  // poza kampanią nie piszemy do zapisu gracza
  try {
    const auto path = game::playerSolutionPath(saveDir_, level_.id);
    std::filesystem::create_directories(path.parent_path());
    // wzorzec bez zmian nie jest budową gracza, zapisujemy to, co gracz miał przed jego wczytaniem
    const bool unchangedReference = ownBuild_ && !game::runCounts(solution_, shownReference_);
    game::saveSolution(path, unchangedReference ? *ownBuild_ : solution_);
  } catch (const std::exception& e) {
    std::printf("Nie zapisano rozwiązania gracza: %s\n", e.what());
  }
}

// wczytuje rodzinę rozwiązań wzorcowych; budowa gracza zostaje odłożona (raz, przy pierwszym pokazaniu).
void App::showSolution(int family) {
  if (references_.empty()) references_ = game::referenceSolutions(kAssets, level_.id);
  if (family < 0 || family >= static_cast<int>(references_.size())) return;
  if (mode_ == Mode::Run) stopRun();
  if (!ownBuild_) {
    ownBuild_ = solution_;
  } else if (shownReference_ && solution_ != *shownReference_) {
    // zmieniony wzorzec nie znika po cichu, zostaje budową gracza (do przywrócenia przyciskiem)
    ownBuild_ = solution_;
    ownBuild_->name.clear();
    ownBuild_->explanation.clear();
    pushToast("Twoje zmiany we wzorcu zachowaliśmy jako Twoją budowę — wrócisz do nich przyciskiem „Wróć do mojej "
              "budowy”.", 8.0);
  }
  solution_ = references_[static_cast<size_t>(family)].solution;
  solution_.levelId = level_.id;
  shownReference_ = solution_;
  shownFamily_ = family;
  editor_ = std::make_unique<Editor>(level_, solution_);
  startErrors_.clear();
}

void App::returnToOwnBuild() {
  if (!ownBuild_) return;
  if (mode_ == Mode::Run) stopRun();
  solution_ = std::move(*ownBuild_);
  ownBuild_.reset();
  shownReference_.reset();
  shownFamily_ = -1;
  editor_ = std::make_unique<Editor>(level_, solution_);
  startErrors_.clear();
}

// nieudany bieg (cel przegrany, czas minął albo nie przeszedł wariant) odblokowuje „Pokaż rozwiązanie”.
void App::noteFailure() {
  if (mode_ != Mode::Run || !sim_ || level_.sandbox) return;
  if (goal_.failed() || (timedOut() && !goal_.achieved()) || (resultRecorded_ && variantsFailed_)) failedOnce_ = true;
}

void App::resetHelp() {
  hintsShown_ = 0;
  failedOnce_ = false;
  references_.clear();
  shownFamily_ = -1;
  ownBuild_.reset();
  shownReference_.reset();
  referenceRun_ = false;
}

void App::pushToast(std::string text, double seconds, bool alarm) {
  constexpr size_t kMaxToasts = 4;  // najstarsze ustępują
  toasts_.push_back({std::move(text), toastClock_ + seconds, alarm});
  if (toasts_.size() > kMaxToasts) toasts_.erase(toasts_.begin());
}

void App::loadLevelIds() {
  levelIds_ = game::listLevelIds(kAssets / "levels");
  levelMedals_.clear();
  for (const std::string& id : levelIds_) {
    try {
      levelMedals_[id] = game::loadLevel(game::levelPath(kAssets, id)).medals;
    } catch (const game::LoadError&) {
      levelMedals_[id] = {};
    }
  }
}

void App::openCampaignLevel(size_t index) {
  if (index >= levelIds_.size()) return;
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  const std::string& id = levelIds_[index];
  try {
    level_ = game::loadLevel(game::levelPath(kAssets, id));
  } catch (const game::LoadError& e) {
    std::printf("Błąd: %s\n", e.what());
    return;
  }
  // stary zapis na płytce nie wczytuje się, leży obok jako kopia, plansza pusta, jedna informacja w rogu
  game::PlayerSolution saved = game::loadPlayerSolution(saveDir_, level_);
  solution_ = std::move(saved.solution);
  if (!saved.info.empty()) pushToast(std::move(saved.info), 12.0);
  editor_ = std::make_unique<Editor>(level_, solution_);
  resetHelp();
  inCampaign_ = true;
  demo_ = false;
  startErrors_.clear();
  cameraMovedByUser_ = false;
  fitCameraToLevel();
  mode_ = Mode::Build;
}

void App::enterSandboxSelect() {
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  if (editor_) editor_->cancel();
  mode_ = Mode::SandboxSelect;
}

void App::setSandboxSupply(game::SandboxSupply supply) {
  uiState_.sandboxSupply = supply;
  saveUiState(game::uiStatePath(saveDir_), uiState_);
}

void App::openSandbox(game::SandboxKind kind) {
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  try {
    level_ = game::loadSandbox(kAssets, kind, uiState_.sandboxSupply);
  } catch (const game::LoadError& e) {
    std::printf("Błąd: %s\n", e.what());
    return;
  }
  uiState_.sandboxKind = kind;  // ostatni wybór zostaje w interfejs.json
  saveUiState(game::uiStatePath(saveDir_), uiState_);
  solution_ = game::Solution{level_.id};  // piaskownica nie zapisuje rozwiązania gracza
  editor_ = std::make_unique<Editor>(level_, solution_);
  inCampaign_ = false;
  demo_ = false;
  startErrors_.clear();
  cameraMovedByUser_ = false;
  fitCameraToLevel();
  mode_ = Mode::Build;
}

void App::leaveToMenu() {
  if (mode_ == Mode::Run) stopRun();
  editor_->cancel();
  mode_ = Mode::Menu;
}

void App::leaveToSelect() {
  if (mode_ == Mode::Run) stopRun();
  savePlayerSolution();
  editor_->cancel();
  // lista, nazwy i miniatury od nowa
  loadLevelIds();
  levelCache_.clear();
  thumbnails_.clear();
  mode_ = Mode::LevelSelect;
}

void App::recordResult() {
  if (!level_.variants.empty()) {  // ten sam układ musi przejść każdy wariant poziomu (bez okna)
    // przegląd końcowy: warianty po kawałku, ok. 8 ms na klatkę, ekran wyniku pokazuje „Sprawdzam warianty…”
    // zamiast zamrożonego okna. Zrzuty i skrypty liczą wszystko w jednej klatce (powtarzalne klatki).
    if (!variantChecker_) {
      variantChecker_ = std::make_unique<game::VariantChecker>(level_, solution_);
      variants_ = {{"podstawowy", true, ""}};
    }
    const uint64_t startNs = SDL_GetTicksNS();
    while (!variantChecker_->step(200)) {
      if (SDL_GetTicksNS() - startNs > 8'000'000) return;  // dokończymy w następnej klatce
    }
    for (const game::VariantOutcome& v : variantChecker_->outcomes()) {
      variants_.push_back(v);
      variantsFailed_ = variantsFailed_ || !v.success;
    }
    variantChecker_.reset();
  }
  resultRecorded_ = true;
  if (variantsFailed_) return;  // bez zaliczenia i bez medali
  referenceRun_ = !game::runCounts(solution_, shownReference_);
  if (referenceRun_) return;    // wzorzec uruchomiony bez zmian, bez zaliczenia i bez medali
  const ui::RunState s = runState();
  const game::RunOutcome outcome{s.goalAtS, s.energyJ, s.costZl};
  if (!inCampaign_) {  // poza kampanią medale tylko do pokazania
    game::Progress scratch;
    winReport_ = game::recordWin(scratch, level_, outcome);
    winReport_->firstWin = false;
    return;
  }
  winReport_ = game::recordWin(progress_, level_, outcome);
  if (!game::saveProgress(game::progressPath(saveDir_), progress_)) {
    std::printf("Nie zapisano postępu w %s\n", game::progressPath(saveDir_).string().c_str());
  }
  savePlayerSolution();
}

std::vector<ui::LevelCard> App::levelCards() {
  if (levelCache_.size() != levelIds_.size()) {  // poziomy wczytujemy raz na wejście w wybór
    levelCache_.clear();
    for (const std::string& id : levelIds_) {
      try {
        levelCache_.push_back(game::loadLevel(game::levelPath(kAssets, id)));
      } catch (const game::LoadError&) {
        game::Level broken;
        broken.id = id;
        broken.name = id + " (błąd pliku)";
        levelCache_.push_back(broken);
      }
    }
  }
  std::vector<ui::LevelCard> cards;
  for (size_t i = 0; i < levelIds_.size(); ++i) {
    const game::Level& l = levelCache_[i];
    ui::LevelCard c;
    c.id = l.id;
    c.name = l.name;
    c.description = l.description;
    c.thresholds = l.medals;
    if (const auto it = progress_.levels.find(l.id); it != progress_.levels.end()) {
      c.completed = it->second.completed;
      c.medals = it->second.medals;
      c.best = it->second.best;
    }
    if (l.bounds.half.x > 0.f) c.texture = thumbnails_.texture(l.id, l, renderer_, 640, 400);
    cards.push_back(c);
  }
  return cards;
}

bool App::resultShown() const {
  if (!(mode_ == Mode::Run && sim_ && !level_.sandbox && (goal_.achieved() || goal_.failed() || timedOut()))) return false;
  constexpr double kBurnRevealS = 1.75;  // spalenie: najpierw czarna część i „✕”, potem okno wyniku
  if (goal_.failed() && !effects_.burntMarks().empty()) return failAt_ && toastClock_ >= *failAt_ + kBurnRevealS;
  return true;
}

void App::handleResultCommand(ui::ResultCommand cmd) {
  switch (cmd) {
    case ui::ResultCommand::Next:
      if (const auto i = campaignIndex()) openCampaignLevel(*i + 1);
      break;
    case ui::ResultCommand::Retry:
      stopRun();
      break;
    case ui::ResultCommand::Menu:
      leaveToSelect();
      break;
    case ui::ResultCommand::ShowSolution:
      stopRun();
      showSolution(0);
      break;
    case ui::ResultCommand::None:
      break;
  }
}

bool App::timedOut() const {
  return sim_ && !level_.sandbox && !goal_.achieved() && sim_->time() >= level_.timeLimitS - 1e-9;
}

void App::advanceSimulation(double frameSeconds) {
  if (mode_ != Mode::Run || !sim_ || paused_ || timedOut() || goal_.failed()) return;
  // tempo zmienia tylko ile kroków wypada na klatkę (stepsForFrame)
  const int steps = game::stepsForFrame(accumulator_, frameSeconds, speed_, sim::kStepDt, kMaxStepsPerFrame);
  for (int i = 0; i < steps; ++i) stepOnce();
}

void App::stepOnce() {
  sim_->step();
  const game::PlacedPart* selected = editor_->selected() ? editor_->findPart(*editor_->selected()) : nullptr;
  history_.onStep(*sim_, bindings_, selected, editor_->selectedJoint());
  if (!level_.sandbox) {  // piaskownica nie ma celu: bez zaliczenia i bez wyniku
    const bool wasAchieved = goal_.achieved();
    goal_.update(level_, *sim_, bindings_);
    if (!wasAchieved && goal_.achieved()) energyAtGoalJ_ = sim_->energy().sourceJ;
  }
}

void App::stepMany(int count) {
  for (int i = 0; i < count; ++i) {
    if (mode_ != Mode::Run || !sim_ || timedOut() || goal_.failed()) return;
    stepOnce();
  }
}

// płytka od spodu jest lustrem lewo-prawo wokół środka płytki, jak prawdziwa płytka odwrócona do góry spodem.
// Kamera odbija rysowanie i przeliczenie kursora, więc klik, narzędzie ścieżki, podpowiedzi i skrypt idą za lustrem.
void App::syncBoardMirror() {
  camera_.mirrored = level_.board.has_value() && boardBottom_;
  camera_.mirrorAxisX = level_.bounds.center.x;
}

void App::drawUi() {
  switch (mode_) {
    case Mode::Menu: {
      switch (ui::drawMainMenu()) {
        case ui::MenuCommand::Play: leaveToSelect(); break;
        case ui::MenuCommand::Sandbox: enterSandboxSelect(); break;
        case ui::MenuCommand::Guide: enterGuide(); break;
        case ui::MenuCommand::Demos: enterDemoSelect(); break;
        case ui::MenuCommand::Quit: quit_ = true; break;
        case ui::MenuCommand::None: break;
      }
      return;
    }
    case Mode::LevelSelect: {
      const ui::SelectResult r = ui::drawLevelSelect(levelCards());
      if (r.back) {
        mode_ = Mode::Menu;
      } else if (r.open >= 0) {
        openCampaignLevel(static_cast<size_t>(r.open));
      }
      return;
    }
    case Mode::SandboxSelect: {
      const ui::SandboxSelectResult r = ui::drawSandboxSelect({uiState_.sandboxKind, uiState_.sandboxSupply});
      if (r.supply) setSandboxSupply(*r.supply);
      if (r.back) {
        mode_ = Mode::Menu;
      } else if (r.open) {
        openSandbox(*r.open);
      }
      return;
    }
    case Mode::DemoSelect: {
      const ui::SelectResult r = ui::drawDemoSelect(demoCards());
      if (r.back) {
        mode_ = Mode::Menu;
      } else if (r.open >= 0) {
        openDemo(static_cast<size_t>(r.open));
      }
      return;
    }
    case Mode::Guide:
      drawGuideUi();
      return;
    case Mode::Build:
    case Mode::Run:
      drawGameUi();
      return;
  }
}

void App::drawGameUi() {
  const ui::RunState state = runState();
  if (resultShown()) {  // wynik jest modalny: panele budowy chowamy
    ui::ResultView v;
    v.levelName = level_.name;
    v.checkingVariants = variantChecker_ != nullptr;
    v.success = goal_.achieved() && !variantsFailed_ && !v.checkingVariants;
    v.failReason = goal_.failed()
                       ? goal_.failReason() + "."
                       : "Przekroczony czas (" + formatDecimal(level_.timeLimitS, 0) + " s) — cel nie został spełniony.";
    for (const game::VariantOutcome& o : variants_) {
      if (!o.success) {
        v.failReason = "Wariant „" + o.name + "”: " + o.failReason + ".";
        break;
      }
    }
    v.variants = variants_;
    if (variantChecker_) {  // częściowe wyniki w trakcie sprawdzania
      v.variants.insert(v.variants.end(), variantChecker_->outcomes().begin(), variantChecker_->outcomes().end());
      v.variantsTotal = variantChecker_->total() + 1;
    }
    v.outcome = {state.goalAtS, state.energyJ, state.costZl};
    v.thresholds = level_.medals;
    if (winReport_) v.report = *winReport_;
    v.partCount = state.partCount;
    v.referenceRun = referenceRun_;
    v.canShowSolution = failedOnce_ && inCampaign_;
    const auto i = campaignIndex();
    v.hasNext = inCampaign_ && i && *i + 1 < levelIds_.size();
    if (!effects_.burntMarks().empty()) {  // okno nie zasłania spalonej części
      v.avoidScreenY = camera_.worldToScreen(effects_.burntMarks().front().at).y / pixelScale_;
    }
    handleResultCommand(ui::drawResultScreen(v));
    return;
  }
  const bool editable = mode_ == Mode::Build;
  if (demo_) {
    ui::drawDemoWorld(level_, level_.gravity, editable, game::hasMovingBodies(level_, solution_));  // zamiast palety tylko suwak grawitacji
  } else {
    if (ui::drawPalette(*editor_, level_, editable, uiState_)) {
      if (!game::saveUiState(game::uiStatePath(saveDir_), uiState_)) {
        std::printf("Nie zapisano stanu interfejsu w %s\n", game::uiStatePath(saveDir_).string().c_str());
      }
    }
    ui::drawInspector(*editor_, solution_, editable);
  }
  switch (ui::drawControls(level_, state, startErrors_)) {
    case ui::Command::Start: startRun(); break;
    case ui::Command::Pause: paused_ = !paused_; break;
    case ui::Command::Reset: stopRun(); break;
    case ui::Command::Menu:
      if (!level_.sandbox) leaveToSelect();
      else if (demo_) leaveToMenu();
      else enterSandboxSelect();  // z sandboxa wraca do wyboru Płytka / Pusta przestrzeń
      break;
    case ui::Command::Step: stepMany(1); break;
    case ui::Command::SpeedFull: speed_ = game::SimSpeed::Full; break;
    case ui::Command::SpeedQuarter: speed_ = game::SimSpeed::Quarter; break;
    case ui::Command::SpeedSixteenth: speed_ = game::SimSpeed::Sixteenth; break;
    case ui::Command::ToggleForces: showForces_ = !showForces_; break;
    case ui::Command::BoardTop: boardBottom_ = false; break;
    case ui::Command::BoardBottom: boardBottom_ = true; break;
    case ui::Command::Hint: hintsShown_ = std::min(hintsShown_ + 1, static_cast<int>(level_.hints.size())); break;
    case ui::Command::ShowSolution: showSolution(0); break;
    case ui::Command::PickSolution: showSolution(ui::pickedSolution()); break;
    case ui::Command::OwnBuild: returnToOwnBuild(); break;
    case ui::Command::None: break;
  }
  if (mode_ == Mode::Run && sim_) ui::drawPlots(history_, game::hasMovingBodies(level_, solution_));
  drawHoverReadout();
  drawWeakPinLabel();
}

void App::drawWeakPinLabel() {
  if (mode_ != Mode::Run || !sim_) return;
  const auto weak = game::weakestPin(*sim_, bindings_);
  if (!weak) return;
  const Vec2 win = camera_.worldToScreen(weak->at) / pixelScale_;
  const std::string text = formatDecimal(weak->ratio * 100.0, 0) + " % limitu";
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  const float gap = 0.04f * camera_.pixelsPerMeter / pixelScale_;  // nad pierścieniem znacznika
  const ImVec2 size = ImGui::CalcTextSize(text.c_str());
  const ImVec2 at{win.x - size.x * 0.5f, win.y - gap - size.y};
  const float pad = 3.f * ui::scale();
  draw->AddRectFilled({at.x - pad, at.y - pad}, {at.x + size.x + pad, at.y + size.y + pad}, ImGui::GetColorU32(ImVec4(ui::palette::kTextOnBrass.x, ui::palette::kTextOnBrass.y, ui::palette::kTextOnBrass.z, 0.85f)), 3.f * ui::scale());
  draw->AddText(at, ImGui::GetColorU32(ui::palette::kBrassLight), text.c_str());
}

int App::run() {
  saveDir_ = game::defaultSaveDir();
  game::migratePlayerSolutions(saveDir_);
  progress_ = game::loadProgress(game::progressPath(saveDir_));
  uiState_ = game::loadUiState(game::uiStatePath(saveDir_));
  loadLevelIds();
  // bez --level gra zaczyna się od menu
  const bool startInMenu = opt_.level.empty();
  const std::filesystem::path firstLevel =
      levelIds_.empty() ? kAssets / "levels" / "02_diode.json" : game::levelPath(kAssets, levelIds_.front());
  try {
    level_ = game::loadLevel(opt_.level.empty() ? firstLevel : opt_.level);
  } catch (const game::LoadError& e) {
    std::printf("Błąd: %s\n", e.what());
    return 2;
  }
  if (solution_.levelId.empty()) solution_.levelId = level_.id;
  editor_ = std::make_unique<Editor>(level_, solution_);
  if (!init()) return 1;

  int width = 0, height = 0, windowW = 0, windowH = 0;
  SDL_GetWindowSizeInPixels(window_, &width, &height);
  camera_.viewportPx = {static_cast<float>(width), static_cast<float>(height)};
  fitCameraToLevel();
  if (startInMenu) mode_ = Mode::Menu;

  lastTicksNs_ = SDL_GetTicksNS();
  while (!quit_) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      handleEvent(e);
    }

    const uint64_t now = SDL_GetTicksNS();
    const double wallSeconds = std::min(0.1, static_cast<double>(now - lastTicksNs_) * 1e-9);
    lastTicksNs_ = now;
    const double simBefore = sim_ ? sim_->time() : 0.0;
    const double frameSeconds = wallSeconds;
    advanceSimulation(frameSeconds);
    stepGuide(frameSeconds);
    const double simDt = (sim_ ? sim_->time() : 0.0) - simBefore;
    if (mode_ == Mode::Run && goal_.achieved() && !resultRecorded_) recordResult();
    noteFailure();

    SDL_GetWindowSizeInPixels(window_, &width, &height);
    SDL_GetWindowSize(window_, &windowW, &windowH);
    // zminimalizowane, nie rysujemy (SDL3 na Windows przy minimalizacji nie zgłasza rozmiaru 0)
    const bool minimized = (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
    if (minimized || width <= 0 || height <= 0 || windowW <= 0) {
      SDL_Delay(16);
      continue;
    }
    pixelScale_ = static_cast<float>(width) / static_cast<float>(windowW);
    camera_.viewportPx = {static_cast<float>(width), static_cast<float>(height)};

    // skala interfejsu z wysokości ekranu (1080 px = 1,0); styl skalowany zawsze od wersji bazowej
    const float scale = std::clamp(static_cast<float>(windowH) / 1080.f, 0.75f, 2.5f);
    if (std::abs(scale - uiScale_) > 0.01f) {
      uiScale_ = scale;
      ImGuiStyle& style = ImGui::GetStyle();
      style = baseStyle_;
      style.ScaleAllSizes(scale);
      style.FontScaleMain = scale;
      ui::setScale(scale);
    }
    // po zmianie rozmiaru albo skali poziom znów mieści się między panelami, chyba że gracz ruszył widok
    if ((width != lastWidth_ || height != lastHeight_) && !cameraMovedByUser_) {
      mode_ == Mode::Guide ? fitGuideCamera() : fitCameraToLevel();
    }
    lastWidth_ = width;
    lastHeight_ = height;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    glViewport(0, 0, width, height);
    glClearColor(kBackground.r / 255.f, kBackground.g / 255.f, kBackground.b / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (mode_ == Mode::Menu || mode_ == Mode::LevelSelect || mode_ == Mode::DemoSelect || mode_ == Mode::SandboxSelect) {
      // ekrany menu: tło low-poly w osobnej kamerze (2,2 m wysokości ekranu), plansza nierysowana
      menuClock_ += frameSeconds;
      render::Camera2D menuCamera;
      menuCamera.viewportPx = camera_.viewportPx;
      menuCamera.center = {0.f, 0.f};
      menuCamera.pixelsPerMeter = camera_.viewportPx.y / 2.2f;
      renderer_.begin(menuCamera);
      render::drawMenuBackdrop(renderer_, menuCamera, menuClock_);
      renderer_.end();
    } else {
      syncBoardMirror();
      renderer_.begin(camera_);
      drawGrid();
      render::SceneView view{&level_, &solution_, sim_.get(), &bindings_,
                             goal_.bodyInZone(), &effects_};
      view.showForces = showForces_;
      view.boardBottom = level_.board && boardBottom_;
      if (editor_) editor_->setBottomView(view.boardBottom);
      // po końcu biegu (porażka po spaleniu) symulacja stoi
      const bool runEnded = mode_ == Mode::Run && sim_ && (goal_.failed() || timedOut());
      effects_.update(view, runEnded && !paused_ ? frameSeconds : simDt);
      if (runEnded && !failAt_) failAt_ = toastClock_;
      for (const std::string& name : effects_.takeBurnt()) pushToast(render::burnToast(name), 6.0, true);
      render::drawScene(renderer_, view);
      if (mode_ == Mode::Build) drawEditorOverlay();
      renderer_.end();
    }

    drawUi();
    toastClock_ += frameSeconds;
    std::erase_if(toasts_, [&](const Toast& t) { return t.until <= toastClock_; });
    if (mode_ == Mode::Build || mode_ == Mode::Run) {
      std::vector<ui::ToastLine> texts;
      for (const Toast& t : toasts_) texts.push_back({t.text, t.alarm});
      ui::drawToasts(texts);
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window_);
  }
  savePlayerSolution();  // wyjście z gry w trakcie poziomu kampanii nie gubi budowy
  return 0;
}

}  // namespace app

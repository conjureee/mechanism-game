// Klasa App: okno SDL, kontekst OpenGL, ImGui i stan całej gry.

#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>

#include "app/Editor.h"
#include "game/Assembly.h"
#include "game/Goal.h"
#include "game/Guide.h"
#include "game/Help.h"
#include "game/History.h"
#include "game/Level.h"
#include "game/LevelIo.h"
#include "game/Progress.h"
#include "game/Runner.h"
#include "game/SimSpeed.h"
#include "render/Camera2D.h"
#include "render/Renderer2D.h"
#include "render/SceneRenderer.h"
#include "render/Thumbnails.h"
#include "ui/Panels.h"
#include "ui/Screens.h"

namespace app {

struct Options {
  std::filesystem::path level;  // --level: poziom otwierany od razu zamiast menu
};

class App {
public:
  explicit App(Options);
  ~App();
  int run();  // kod wyjścia procesu

private:
  enum class Mode { Menu, LevelSelect, DemoSelect, SandboxSelect, Guide, Build, Run };

  bool init();
  void shutdown();
  void handleEvent(const SDL_Event&);
  void syncBoardMirror();
  void fitCameraToLevel();
  void startRun();
  void stopRun();
  void advanceSimulation(double frameSeconds);
  void stepOnce();                 // dokładnie jeden krok symulacji (z celem poziomu)
  void pickInRun(Vec2 world);      // zaznaczenie w biegu (bez edycji)
  void stepMany(int count);        // krok po kroku, bez czekania na klatki (przycisk „Krok”, skrypt)
  bool timedOut() const;
  void drawGrid();
  void drawEditorOverlay();
  void drawUi();
  void drawGameUi();
  void drawHoverReadout();
  void drawWeakPinLabel();  // etykieta „N % limitu” przy znaczniku najsłabszego sworznia
  // menu, wybór poziomu, postęp
  void openCampaignLevel(size_t index);  // poziom z wyboru: wczytaj poziom i zapisane rozwiązanie gracza
  void leaveToMenu();                    // z pokazu: do menu głównego (nie ma wyboru poziomu)
  void enterSandboxSelect();             // wybór Płytka / Pusta przestrzeń i złącza płytki
  void openSandbox(game::SandboxKind);   // Sandbox: wybrany tryb, bez kampanii i postępu; wybór zostaje w UiState
  void setSandboxSupply(game::SandboxSupply);
  void leaveToSelect();                  // zapisz rozwiązanie gracza i wróć do wyboru poziomu
  // Poradnik, lista części, karta i żywy obwód (level_ i solution_ to obwód karty, symulacja biegnie sama)
  void enterGuide();
  void openGuidePart(const std::string& typeId);
  void setGuideSlider(int index);
  void restartGuide();
  void stepGuide(double frameSeconds);
  void fitGuideCamera();
  void drawGuideUi();
  void enterDemoSelect();                // Pokazy: lista scen z assets/demos
  void openDemo(size_t index);           // scena pokazu: poziom i rozwiązanie, bieg od razu; nic nie zapisuje
  std::vector<ui::LevelCard> demoCards();
  void recordResult();                   // raz na przebieg, po spełnieniu celu: medale, rekordy, zapis
  void savePlayerSolution();
  // rozwiązania wzorcowe, budowa gracza odkładana przed wczytaniem i przywracana przyciskiem
  void showSolution(int family);
  void returnToOwnBuild();
  void resetHelp();                      // nowy poziom: bez podpowiedzi, porażek i pokazanego wzorca
  void noteFailure();                    // po klatce: nieudany bieg odblokowuje „Pokaż rozwiązanie”
  std::vector<ui::LevelCard> levelCards();
  std::optional<size_t> campaignIndex() const;  // pozycja bieżącego poziomu na liście poziomów
  bool resultShown() const;
  void handleResultCommand(ui::ResultCommand);
  ui::RunState runState() const;

  Options opt_;
  SDL_Window* window_ = nullptr;
  SDL_GLContext gl_ = nullptr;
  render::Renderer2D renderer_;
  render::Camera2D camera_;
  render::Effects effects_;  // znaki spalenia, tylko obraz
  float pixelScale_ = 1.f;  // piksele framebuffera na jednostkę współrzędnych okna
  ImGuiStyle baseStyle_{};       // styl przy skali 1,0, skalowany od nowa przy zmianie rozdzielczości
  float uiScale_ = 0.f;
  bool cameraMovedByUser_ = false;  // dopóki false, kamera sama dopasowuje się do poziomu
  int lastWidth_ = 0, lastHeight_ = 0;

  game::Level level_;
  game::Solution solution_;
  std::unique_ptr<Editor> editor_;
  bool quit_ = false;

  Mode mode_ = Mode::Build;
  bool paused_ = false;
  game::SimSpeed speed_ = game::SimSpeed::Full;  // tempo poza pauzą: liczba kroków na klatkę (kStepDt bez zmian)
  game::RunHistory history_;                      // próbki wykresów, zbierane w stepOnce (co 8 kroków)
  bool boardBottom_ = false;                      // płytka od spodu (ścieżki na wierzchu, klik w ścieżki)
  bool showForces_ = true;                        // strzałki sił i momentu (kolor naprężenia jest zawsze w biegu)
  double markTimeS_ = 0;                          // skrypt: `mark` zapamiętuje czas symulacji
  std::vector<std::string> startErrors_;
  // komunikaty w rogu („Spaliła się: …”, odłożony stary zapis), tekst i czas zegara okna do zniknięcia
  struct Toast {
    std::string text;
    double until = 0;
    bool alarm = false;
  };
  std::vector<Toast> toasts_;
  double toastClock_ = 0;
  // po spaleniu okno wyniku czeka kBurnRevealS, żeby było widać spaloną część
  std::optional<double> failAt_;  // toastClock_ w chwili porażki
  void pushToast(std::string text, double seconds, bool alarm = false);
  std::unique_ptr<sim::Simulation> sim_;
  std::optional<sim::ComponentRef> heldButton_;  // przycisk trzymany myszą w biegu
  game::SimBindings bindings_;
  game::GoalTracker goal_;
  double accumulator_ = 0;
  double energyAtGoalJ_ = 0;  // energia baterii w chwili spełnienia celu
  uint64_t lastTicksNs_ = 0;

  // postęp gracza i ekrany menu
  std::filesystem::path saveDir_;
  game::Progress progress_;
  game::UiState uiState_;  // zwinięte grupy palety (interfejs.json obok postępu)
  std::map<std::string, game::MedalThresholds> levelMedals_;  // progi medali poziomów kampanii (menu)
  void loadLevelIds();
  std::vector<std::string> levelIds_;     // poziomy kampanii w kolejności (assets/levels)
  std::vector<game::Level> levelCache_;   // wczytane do kart wyboru
  std::vector<game::DemoInfo> demos_;     // Pokazy (assets/demos), w kolejności id
  std::vector<std::pair<game::Level, game::Solution>> demoCache_;  // sceny pokazów do miniatur
  render::LevelThumbnails thumbnails_;
  double menuClock_ = 0;                  // czas tła menu (falowanie siatki, obrót kół)
  std::optional<game::WinReport> winReport_;
  std::vector<game::VariantOutcome> variants_;  // przebieg podstawowy i warianty po spełnieniu celu
  bool variantsFailed_ = false;
  std::unique_ptr<game::VariantChecker> variantChecker_;  // warianty w trakcie sprawdzania (po kawałku na klatkę)
  bool resultRecorded_ = false;
  // pomoc w poziomie
  int hintsShown_ = 0;
  bool failedOnce_ = false;                       // była nieudana próba, można pokazać rozwiązanie
  std::vector<game::ReferenceSolution> references_;  // rodziny rozwiązań poziomu (wczytane przy pierwszym pokazaniu)
  int shownFamily_ = -1;
  std::optional<game::Solution> ownBuild_;        // budowa gracza sprzed wczytania wzorca
  std::optional<game::Solution> shownReference_;  // wczytany wzorzec, bieg bez zmian nie daje medali
  bool referenceRun_ = false;                     // ostatni bieg: wzorzec bez zmian
  bool demo_ = false;        // pokaz, bez palety i narzędzi budowy, tylko suwak grawitacji i przyciski biegu
  bool inCampaign_ = false;
  std::string guideType_, guideSearch_;
  size_t guideIndex_ = 0;
  game::GuideReading guideReading_;
  game::History guideHistory_{900};  // próbki odczytu do wykresu (co 4 kroki: 15 s)
  int guideSteps_ = 0;
  std::optional<double> guideNoted_;  // skrypt: `note reading`  // poziom otwarty z wyboru: liczy się postęp, rozwiązanie zapisuje się samo
};

}  // namespace app

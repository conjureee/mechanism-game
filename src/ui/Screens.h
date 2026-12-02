// Ekrany gry.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "game/Level.h"
#include "game/Progress.h"
#include "game/Runner.h"
#include "game/Sandbox.h"
#include "ui/MenuEntries.h"

struct ImFont;

namespace ui {

// Ekrany gry: menu główne, wybór poziomu, wynik przebiegu. Nowoczesny, płaski wygląd: duże lekkie
// tytuły, zaokrąglone karty i przyciski, mosiężny akcent (ui/Theme). Tło low-poly rysuje renderer pod spodem.

void setFonts(ImFont* light, ImFont* semibold);  // tytuły (Segoe UI Light) i nagłówki (Semibold)

MenuCommand drawMainMenu();

struct LevelCard {
  std::string id, name, description;
  bool completed = false;
  game::Medals medals;
  game::RunOutcome best;
  game::MedalThresholds thresholds;
  unsigned texture = 0;  // miniatura (tekstura OpenGL), 0 = brak
};
struct SelectResult {
  bool back = false;
  int open = -1;  // indeks klikniętej karty
};
SelectResult drawLevelSelect(const std::vector<LevelCard>&);
// Pokazy: te same karty, description = „na co patrzeć”; bez medali, postępu i blokad.
SelectResult drawDemoSelect(const std::vector<LevelCard>&);

// wybór sandboxa, dwie karty (Płytka, Pusta przestrzeń) i złącze zasilania płytki.
struct SandboxChoice {
  game::SandboxKind kind = game::SandboxKind::Board;      // ostatni wybór (obrys karty)
  game::SandboxSupply supply = game::SandboxSupply::Dc12V;
};
struct SandboxSelectResult {
  bool back = false;
  std::optional<game::SandboxKind> open;          // kliknięta karta
  std::optional<game::SandboxSupply> supply;      // zmienione złącze płytki
};
SandboxSelectResult drawSandboxSelect(const SandboxChoice&);

enum class ResultCommand { None, Next, Retry, Menu, ShowSolution };
struct ResultView {
  std::string levelName;
  bool success = false;
  std::string failReason;
  game::RunOutcome outcome;
  game::MedalThresholds thresholds;
  game::WinReport report;
  int partCount = 0;
  bool hasNext = false;       // jest następny poziom w kampanii
  std::vector<game::VariantOutcome> variants;  // podstawowy i warianty (puste, poziom bez wariantów)
  bool checkingVariants = false;  // warianty jeszcze liczone: „Sprawdzam warianty…”, variants to wyniki dotąd
  size_t variantsTotal = 0;       // przy checkingVariants: ile wierszy będzie razem z podstawowym
  // wysokość (px okna) spalonej części, okno staje w drugiej połowie ekranu i nie przyciemnia sceny
  std::optional<float> avoidScreenY;
  // po porażce przycisk „Pokaż rozwiązanie”; referenceRun, przeszło rozwiązanie wzorcowe bez zmian
  bool canShowSolution = false;
  bool referenceRun = false;
};
ResultCommand drawResultScreen(const ResultView&);

}  // namespace ui

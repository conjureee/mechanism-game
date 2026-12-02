// Interfejs paneli ImGui i skala interfejsu.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/Editor.h"
#include "game/History.h"
#include "game/Level.h"
#include "game/Progress.h"
#include "game/SimSpeed.h"
#include "sim/world/Components.h"

namespace ui {

// Skala interfejsu: 1,0 przy wysokości ekranu 1080 px. Wszystkie wymiary paneli przez nią przechodzą.
void setScale(float);
float scale();
// Szerokość pasów zajętych przez lewe i prawe panele (z marginesami), kamera mieści poziom między nimi.
float leftPanelSpace();
float rightPanelSpace();
// Dolna krawędź okna biegu z ostatniej klatki, okno wykresów leży pod nim w prawej kolumnie.
float controlsBottom();

struct RunState {
  bool running = false, paused = false;
  double timeS = 0, energyJ = 0, costZl = 0;
  int partCount = 0;
  bool goalAchieved = false, timedOut = false;
  double goalAtS = 0, heldS = 0;
  game::SimSpeed speed = game::SimSpeed::Full;  // wybrane tempo (przy pauzie: to, do którego wrócimy)
  game::EnergyLine balance;                     // bilans energii z dziennika (linia pod „Energia”)
  bool forces = true;                           // „Siły”: strzałki sił w sworzniach i moment silnika
  bool boardBottom = false;                     // płytka widziana od spodu (ścieżki)
  bool demo = false;                            // pokaz, tylko Start, Pauza, Reset i Menu
  // pomoc w panelu poziomu, podpowiedzi stopniowane i rozwiązania wzorcowe
  std::vector<std::string> hints;               // podpowiedzi poziomu, od ogólnej do szczegółowej
  int hintsShown = 0;                           // ile już odsłonięto
  bool canShowSolution = false;                 // po pierwszej nieudanej próbie
  std::vector<std::string> solutionNames;       // rodziny rozwiązań wzorcowych (do wyboru)
  int shownSolution = -1;                       // wczytana rodzina (-1: budowa gracza)
  std::string explanation;                      // dlaczego wczytane rozwiązanie działa
};

enum class Command { None, Start, Pause, Reset, Menu, Step, SpeedFull, SpeedQuarter, SpeedSixteenth, ToggleForces,
                     BoardTop, BoardBottom, Hint, ShowSolution, PickSolution, OwnBuild };

// rodzina wybrana w panelu poziomu przy Command::PickSolution.
int pickedSolution();

Command drawControls(const game::Level&, const RunState&, const std::vector<std::string>& startErrors);
// `gravity` (m/s²): suwak w piaskownicy zmienia tę wartość; wywołujący przekazuje pole poziomu, UI nie dotyka Level.
// Zwraca true, gdy gracz zwinął albo rozwinął grupę (UiState do zapisania).
bool drawPalette(app::Editor&, const game::Level&, bool editable, game::UiState&);
void drawInspector(app::Editor&, game::Solution&, bool editable);
// panel pokazu w miejscu palety, tylko suwak grawitacji (zmiana działa od następnego startu) i podpowiedzi
// widoku. `editable`: bieg zatrzymany.
// `moving`: bez ruchomych brył suwak grawitacji nic nie zmienia i go nie ma.
void drawDemoWorld(const game::Level&, double& gravity, bool editable, bool moving);

enum class ReadoutKind { Battery, Motor, Wire, Switch, Resistor, Light, Capacitor, Diode, Bjt, Mosfet, OpAmp, Regulator, Supply };
// Podpowiedź przy sworzniu: siła i granica zerwania (limit <= 0: sworzeń nie pęka).
void drawPinTooltip(double newtons, double limitN);
// Podpowiedź przy strzałce momentu silnika (moment reakcji w N·m).
void drawTorqueTooltip(double newtonMeters);
// `pinout` (płytka): obudowa i nóżki, ta sama linia „Nóżki: …” co w podpowiedzi palety.
void drawReadoutTooltip(const std::string& title, ReadoutKind, const sim::Readout&, std::string_view description = {},
                        const std::string& pinout = {});
// podpis części pod kursorem (budowa, bieg, sandbox, pokazy), nazwa i, na płytce, nóżki (jak w palecie).
void drawPartTooltip(const std::string& title, const std::string& pinout);
// radio, energia pochłonięta przez wejście wobec progu i stan.
void drawRadioTooltip(const std::string& title, double absorbedUJ, double criticalUJ, bool broken, std::string_view description);

// Podpowiedź z tytułem i opisem, ten sam styl co opis części w palecie (np. medale i warianty na ekranie wyniku).

// Poradnik. Lewa kolumna jak paleta (wyszukiwarka, grupy, wiersze z miniaturą), obok karta części:
// opis, wzór, rysunek obudowy z podpisanymi nóżkami i żywy obwód (suwak i odczyt). Obwód rysuje scena obok karty.
struct GuidePin {
  float x = 0, y = 0;  // położenie nóżki na rysunku, 0-1 (y w dół)
  std::string label;
};
struct GuideView {
  std::vector<std::string> parts;  // wyniki wyszukiwania w kolejności palety
  std::string selected, search;
  std::string_view text, formula, formulaNote;
  std::string caption, pinout;
  unsigned picture = 0;            // rysunek obudowy (tekstura), 0, brak
  float pictureAspect = 2.f;       // szerokość / wysokość wycinka
  float uv0x = 0, uv0y = 0, uv1x = 1, uv1y = 1;  // wycinek tekstury (0-1, y w dół), zbliżenie na obudowę
  std::vector<GuidePin> pins;
  std::string sliderLabel;
  std::vector<std::string> sliderTexts;
  int sliderIndex = 0;
  std::string meterLabel, meterText;
  std::string burnt;               // niepuste: nazwa spalonej części obwodu
  const game::History* plot = nullptr;
  const char* plotUnit = "V";
};
struct GuideAction {
  bool back = false;
  std::optional<std::string> open, search;
  std::optional<int> slider;
};
GuideAction drawGuide(const GuideView&);
// Prawa krawędź kolumn poradnika (px okna), obwód na scenie stoi na prawo od niej.
float guidePanelsRight();

// komunikaty w prawym dolnym rogu, najnowszy na dole. `alarm`, tekst w kolorze błędu (spalenie).
struct ToastLine {
  std::string text;
  bool alarm = false;
};
void drawToasts(const std::vector<ToastLine>&);

}  // namespace ui

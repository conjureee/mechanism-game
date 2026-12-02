// Postęp gracza: ukończone poziomy, rekordy, medale.

#pragma once

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "game/Level.h"
#include "game/Sandbox.h"

namespace game {

// Postęp gracza: ukończone poziomy, rekordy, medale. Zapis w katalogu użytkownika.

struct RunOutcome {
  double timeS = 0, energyJ = 0, costZl = 0;
  bool operator==(const RunOutcome&) const = default;
};

struct Medals {
  bool time = false, energy = false, cost = false;
  int count() const { return static_cast<int>(time) + static_cast<int>(energy) + static_cast<int>(cost); }
  bool operator==(const Medals&) const = default;
};

// Kategorie, w których poziom daje medal (próg > 0); tylko te pokazujemy i liczymy.
Medals availableMedals(const MedalThresholds&);
// Zdobyte medale ograniczone do kategorii, które poziom dziś daje (stary zapis mógł mieć medal z usuniętej kategorii).
Medals earnedAvailable(const Medals& earned, const MedalThresholds&);

// Medal w kategorii, gdy wynik ≤ próg; próg 0 = poziom nie daje medalu w tej kategorii.
Medals medalsFor(const MedalThresholds&, const RunOutcome&);

// Gwiazdki poziomu (0-3): 0 = nieukończony, 1 = ukończony, 2 = co najmniej połowa progów, 3 = wszystkie progi.
// Poziom bez progów daje od razu 3 gwiazdki.
int starsFor(bool completed, const Medals& earned, const MedalThresholds&);

struct LevelRecord {
  bool completed = false;
  RunOutcome best;  // każda wielkość osobno najlepsza (najmniejsza) ze wszystkich wygranych
  Medals medals;    // zdobyte kiedykolwiek
  bool operator==(const LevelRecord&) const = default;
};

struct Progress {
  std::map<std::string, LevelRecord> levels;
  bool operator==(const Progress&) const = default;
};

struct WinReport {
  Medals medals;  // zdobyte w tym przebiegu
  bool firstWin = false;
  bool newRecordTime = false, newRecordEnergy = false, newRecordCost = false;
};
WinReport recordWin(Progress&, const Level&, const RunOutcome&);

Progress loadProgress(const std::filesystem::path&);               // brak albo uszkodzony plik -> pusty postęp
// Tworzy katalog; zapis przez plik tymczasowy. false, gdy zapis się nie udał (poprzedni plik zostaje).
bool saveProgress(const std::filesystem::path&, const Progress&);

// Stan interfejsu zapamiętywany między uruchomieniami (osobny plik obok postępu, nie psuje zapisu postępu).
struct UiState {
  std::set<std::string> collapsedGroups;  // groupId zwiniętych kategorii palety
  SandboxKind sandboxKind = SandboxKind::Board;       // ostatni wybór trybu sandboxa
  SandboxSupply sandboxSupply = SandboxSupply::Dc12V;  // i złącza zasilania płytki
  bool operator==(const UiState&) const = default;
};
UiState loadUiState(const std::filesystem::path&);  // brak albo uszkodzony plik -> domyślny stan
bool saveUiState(const std::filesystem::path&, const UiState&);
std::filesystem::path uiStatePath(const std::filesystem::path& saveDir);

std::filesystem::path defaultSaveDir();  // %APPDATA%/Mechanizm, bez APPDATA, ./zapis
std::filesystem::path progressPath(const std::filesystem::path& saveDir);
std::filesystem::path playerSolutionPath(const std::filesystem::path& saveDir, std::string_view levelId);
// Id poziomu po zmianach nazw (np. 02_dioda -> 02_diode); inne id bez zmian. loadProgress przenosi wpisy sam.
std::string currentLevelId(const std::string& savedId);
// Rozwiązania gracza zapisane pod starym id przenosi pod nowe (z poprawionym level_id); istniejący nowy zapis wygrywa.
void migratePlayerSolutions(const std::filesystem::path& saveDir);

// rozwiązanie gracza przy wejściu na poziom. Zapis w starym formacie na poziomie z płytką nie wczytuje się:
// plik przechodzi obok jako kopia, plansza jest pusta, `info` niesie jedną informację.
// Brak albo uszkodzony zapis, albo zapis innego poziomu, pusta plansza bez informacji.
inline constexpr std::string_view kOldSolutionSetAsideInfo =
    "Twoje stare rozwiązanie z poprzedniej wersji płytki zostało zachowane jako kopia. Plansza zaczyna się pusta.";
// Uszkodzony zapis (nie da się go odczytać) też przechodzi obok, jako <id>.uszkodzony.json, z własną informacją.
inline constexpr std::string_view kCorruptSolutionSetAsideInfo =
    "Twojego zapisu tego poziomu nie dało się odczytać — odłożyliśmy go jako kopię. Plansza zaczyna się pusta.";
// Zapis, który nie pasuje do obecnego poziomu (np. płytka zmalała), przechodzi obok jako <id>.nie-pasuje.json.
inline constexpr std::string_view kMismatchedSolutionSetAsideInfo =
    "Twoje rozwiązanie nie mieści się na nowej, mniejszej płytce — zachowaliśmy je jako kopię. Plansza zaczyna się pusta.";
struct PlayerSolution {
  Solution solution;
  std::string info;  // pusta, gdy nie ma czego mówić
};
PlayerSolution loadPlayerSolution(const std::filesystem::path& saveDir, const Level&);

}  // namespace game

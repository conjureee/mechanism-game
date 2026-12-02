// Model danych poziomu i rozwiązania (części, przewody, cele).

#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/Vec2.h"
#include "game/Board.h"
#include "sim/Materials.h"

namespace game {

struct PlacedPart {
  int id;  // części poziomu < 100, części gracza ≥ 100
  std::string type;
  Vec2 pos;
  int rotationQuarter = 0;
  bool closed = true;         // przełącznik
  bool normallyOpen = false;  // krańcówka: NO / NC
  std::map<std::string, double> params;  // parametry z suwaków (np. teeth); brak = wartość domyślna typu
  int layer = 1;              // warstwa rysowania i nachodzenia: 0 tył, 1 środek, 2 przód
  bool operator==(const PlacedPart&) const = default;
};

struct Endpoint {
  int partId;
  int terminal;
  bool operator==(const Endpoint&) const = default;
};

struct WireDef {
  int id;
  Endpoint a, b;
  std::vector<Vec2> path;  // łamana od zacisku a do zacisku b
  double crossSectionMm2 = 0.5;
  bool operator==(const WireDef&) const = default;
};

struct TerrainBox {
  Vec2 center, half;
  float angleDeg;
  sim::MaterialId material;
  bool operator==(const TerrainBox&) const = default;
};

struct Zone {
  Vec2 center, half;
  bool operator==(const Zone&) const = default;
};

// Światło do zapalenia: żarówka albo LED poziomu musi świecić co najmniej na minLight (1,0 = znamionowo).
struct LightGoal {
  int partId;
  double minLight;
  bool operator==(const LightGoal&) const = default;
};

// obciążenie (żarówka / LED poziomu) ma działać dokładnie wtedy, gdy poziom trzyma wciśnięty przycisk.
// Po każdej zmianie stanu przycisku (wciśnięcie, puszczenie) jest settleS na rozgrzanie lub ostygnięcie włókna;
// poza tymi chwilami „działa” znaczy light ≥ minLight. Cel spełniony, gdy przebieg dotrwa do limitu czasu bez błędu.
struct FollowGoal {
  int buttonPartId = 0, loadPartId = 0;
  double minLight = 0.1, settleS = 0.25;
  bool operator==(const FollowGoal&) const = default;
};

// spaw kawałków stali poziomu (część weld_pieces) musi powstać, a afterS po nim przebieg trwa dalej,
// cel spełniony, gdy przez ten czas nie zadziałał żaden warunek porażki (np. no_damage).
struct WeldGoal {
  int partId = 0;
  double afterS = 2.0;
  bool operator==(const WeldGoal&) const = default;
};

// impuls cewki ma spalić radia `burn` i oszczędzić radia `intact` (części radio poziomu). Spalenie radia
// z `intact` to porażka od razu; cel spełniony afterS po spaleniu ostatniego z `burn`.
struct PulseGoal {
  std::vector<int> burn, intact;
  double afterS = 1.0;
  bool operator==(const PulseGoal&) const = default;
};

// zasilanie awaryjne. Do zaniku sieci (source_schedule źródła sourcePartId) ogniwa i akumulatory gracza
// nie pracują: średni |I| każdego w oknie 0,1 s (po settleS od startu) nie większy niż maxCellA, ani rozładowanie, ani
// prąd wsteczny z sieci. Od zaniku + settleS lampa poziomu świeci (light ≥ minLight) nieprzerwanie przez holdS.
struct BackupGoal {
  int lampPartId = 0, sourcePartId = 0;
  double minLight = 0.1, settleS = 0.5, holdS = 20.0, maxCellA = 0.01;
  bool operator==(const BackupGoal&) const = default;
};

// Cel: wszystkie warunki naraz, nieprzerwanie przez holdSeconds. bodyPartId = 0, bez warunku „ciało w strefie”.
struct Goal {
  int bodyPartId = 0;  // część stała (kulka, ciężarek, tłok), która ma trafić do strefy
  Zone zone{};
  double holdSeconds = 0;
  std::vector<LightGoal> lights = {};
  double darkUntilS = 0;  // > 0: światła celu nie mogą świecić przed tą chwilą (inaczej porażka)
  std::optional<FollowGoal> follow = std::nullopt;  // JSON `follow`: obciążenie idzie za przyciskiem (zamiast hold_s)
  bool noDamage = false;    // JSON `no_damage`: spalona (przepalona) część albo przewód = porażka
  bool noDamageAllowFuses = false;  // JSON `no_damage_allow_fuses`: przy no_damage przepalony bezpiecznik wolno
  std::optional<WeldGoal> weld = std::nullopt;  // JSON `weld`: {part_id, after_s} (zamiast hold_s)
  std::optional<PulseGoal> pulse = std::nullopt;  // JSON `pulse`: {burn, intact, after_s} (zamiast hold_s)
  std::optional<BackupGoal> backup = std::nullopt;  // JSON `backup`: zasilanie awaryjne (zamiast hold_s)
  // > 0, po spełnieniu warunków (hold_s) przebieg trwa do tej chwili, a warunki porażki (no_damage) dalej
  // obowiązują; np. poziom zwiera obwód po zapaleniu lampy i sprawdza, czy zabezpieczenie zadziałało.
  double surviveUntilS = 0;
  double maxSupplyA = 0;    // JSON `max_supply_a`: > 0, średni |I| źródeł przemiennych w oknie 0,1 s nie większy
  bool operator==(const Goal&) const = default;
};

// Progi medali: wynik ≤ próg daje medal; 0 = brak medalu w tej kategorii.
struct MedalThresholds {
  double timeS = 0, energyJ = 0, costZl = 0;
  bool operator==(const MedalThresholds&) const = default;
};

enum class JointKind { Bolt, Pin };

// Złącze (śruba albo sworzeń) w punkcie siatki 5 cm: łączy wskazane części, opcjonalnie ze światem.
struct Joint {
  int id;
  JointKind kind;
  Vec2 pos;
  std::vector<int> parts;  // części połączone w tym punkcie
  bool anchored = false;   // także do świata (punkt leży na terenie)
  bool operator==(const Joint&) const = default;
};

// przycisk wciskany przez poziom (wejście środowiska), zwarty w [tOnS, tOffS).
struct ButtonPress {
  int partId;
  double tOnS, tOffS;
  bool operator==(const ButtonPress&) const = default;
};

// źródło przemienne poziomu (sieć) wyłączane przez poziom (wejście środowiska), od tOffS nie daje
// napięcia i ma rozwarte zaciski. Wyłączenie jest skwantowane do kroku symulacji: działa od pierwszego kroku, który
// zaczyna się w chwili ≥ tOffS (stan sprawdzany na początku kroku), więc tOffS między krokami opóźnia zanik o < 1 krok.
struct SourceOff {
  int partId;
  double tOffS;
  bool operator==(const SourceOff&) const = default;
};

// Wariant poziomu: ten sam układ gracza sprawdzany przy innych wciśnięciach przycisku i parametrach części
// poziomu. Poziom jest zaliczony, gdy przechodzi przebieg podstawowy i każdy wariant.
struct LevelVariant {
  std::string name;
  std::optional<std::vector<ButtonPress>> buttonPresses;  // brak = jak w poziomie
  std::map<int, std::map<std::string, double>> params;    // id części poziomu -> parametry nadpisane
  std::optional<std::vector<SourceOff>> sourceSchedule = std::nullopt;  // brak = jak w poziomie
  bool operator==(const LevelVariant&) const = default;
};

struct Level {
  std::string id, name, description;
  double ambientC = 20;
  Zone bounds;
  std::vector<TerrainBox> terrain;
  std::vector<PlacedPart> fixedParts;
  std::map<std::string, int> inventory;  // typ -> limit sztuk
  std::map<std::string, std::pair<double, double>> paramLimits;  // „typ.parametr” -> [min, max] w tym poziomie
  double wireBudgetM = 0;
  double maxWireSectionMm2 = 0;    // JSON `max_wire_section_mm2`: > 0, grubszych przewodów nie ma w zestawie
  Goal goal;
  double timeLimitS = 30;
  MedalThresholds medals;
  std::vector<Joint> fixedJoints;  // złącza części poziomu
  bool sandbox = false;            // piaskownica: bez zestawu, budżetu przewodu i celu
  double gravity = 9.81;           // m/s²
  int physicsSubsteps = 1;         // podkroki fizyki na krok symulacji (1-64)
  std::optional<int> plotPartId;   // JSON `plot_part_id`: pokaz zaznacza tę część, więc wykres od razu pokazuje jej prąd
  double pinDamping = 0.0;         // JSON `pin_damping`: tarcie lepkie w łożyskach sworzni, N·m·s/rad (0-1)
  std::optional<Board> board;      // budowa na płytce PCB (ścieżki zamiast przewodów)
  std::vector<Trace> traces;       // ścieżki wytrawione w płytce poziomu (id < 100), gracz ich nie zmienia
  std::vector<ButtonPress> buttonPresses;  // JSON `button_presses`: [{part_id, t_on, t_off}]
  std::vector<SourceOff> sourceSchedule;   // JSON `source_schedule`: [{part_id, t_off}]
  std::vector<LevelVariant> variants;      // JSON `variants`: [{name, button_presses?, source_schedule?, params?}]
  std::vector<std::string> hints;          // JSON `hints`, podpowiedzi od ogólnej do szczegółowej
  bool operator==(const Level&) const = default;
};

// wersja zapisu rozwiązania. 1 (brak klucza `format`), płytka w starej skali (oczka co 1 cm w świecie);
// 2, jedna skala 2,54 mm i obudowy części.
inline constexpr int kSolutionFormat = 2;

struct Solution {
  std::string levelId;
  std::vector<PlacedPart> parts;
  std::vector<WireDef> wires;
  std::vector<Joint> joints;
  std::vector<Trace> traces;  // ścieżki na płytce (tylko poziomy z płytką)
  int format = kSolutionFormat;  // JSON `format`; na końcu, żeby inicjalizacja {id, części, …} się nie zmieniła
  // rozwiązania wzorcowe, nazwa rodziny i 2-3 zdania, dlaczego działa (JSON `name`, `explanation`)
  std::string name, explanation;
  bool operator==(const Solution&) const = default;
};

}  // namespace game

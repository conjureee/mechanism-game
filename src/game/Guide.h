// Model kart Poradnika.

#pragma once

#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/Assembly.h"
#include "game/Level.h"

namespace game {

// Poradnik. Każda część elektryczna z palety ma kartę: opis w prostych słowach, jeden wzór i mały żywy
// obwód, prawdziwe części na stole warsztatowym, liczone tą samą symulacją co poziomy. Jeden suwak zmienia jedną
// rzecz w obwodzie, a odczyt pokazuje skutek (np. rezystor ↔ prąd LED).

// Co zmienia suwak obwodu.
enum class GuideTarget {
  Param,   // parametr części (klucz `key`), np. opór rezystora
  Closed,  // przełącznik: 0 rozwarty, 1 zwarty
  Flip,    // część wpięta odwrotnie (zaciski 0 i 1 zamienione, obrót o 180°): 0 normalnie, 1 odwrotnie
  Press,   // przycisk wciśnięty przez cały bieg: 0 puszczony, 1 wciśnięty
};

struct GuideSlider {
  std::string label;
  int partId = 0;
  GuideTarget target = GuideTarget::Param;
  std::string key;               // GuideTarget::Param
  std::vector<double> values;    // kolejne położenia suwaka
  std::vector<std::string> texts;  // podpis każdego położenia („470 Ω”, „włączony”)
  size_t initial = 0;            // położenie na starcie karty
};

enum class GuideMeasure { Current, Light, Voltage, Speed };

// Odczyt obwodu: prąd części (mA), jasność (%), napięcie między dwoma zaciskami (V) albo obroty silnika (obr/min).
struct GuideMeter {
  std::string label;
  GuideMeasure measure = GuideMeasure::Current;
  int partId = 0;                       // Current, Light, Speed
  std::pair<int, int> plus{}, minus{};  // Voltage: (część, zacisk)
  bool peak = false;                    // przebieg przemienny: największa wartość z ostatnich 0,1 s
};

struct GuideCircuit {
  std::string id;       // = typ części karty
  std::string caption;  // schemat słowami: „Akumulator 12 V -> rezystor -> LED”
  Level level;          // stół bez celu (sandbox), w środku części
  Solution solution;    // obwód przy położeniu `slider.initial`
  GuideSlider slider;
  GuideMeter meter;
  bool plot = false;    // pod odczytem wykres w czasie (ładowanie kondensatora)
};

struct GuideCard {
  std::string_view typeId, text, formula, formulaNote;
};

// Karty w kolejności palety: grupy, a w grupie kolejność katalogu. Każda część elektryczna z palety ma kartę.
std::span<const GuideCard> guideCards();
const GuideCard* findGuideCard(std::string_view typeId);
// Typy części do listy poradnika: jak paleta sandboxa (części elektryczne z palety, z zworką), przefiltrowane
// wyszukiwarką palety (partMatchesSearch).
std::vector<std::string> guideParts(std::string_view search = {});

// Obwód karty (rzuca std::out_of_range dla typu bez karty).
const GuideCircuit& guideCircuit(std::string_view typeId);
// Poziom i rozwiązanie przy położeniu suwaka `index`.
Solution guideSolution(const GuideCircuit&, size_t index);
// Po zbudowaniu symulacji: zmiany suwaka, których nie zapisuje się w rozwiązaniu (wciśnięty przycisk).
void applyGuideRuntime(const GuideCircuit&, size_t index, sim::Simulation&, const SimBindings&);

// Chwilowa wartość odczytu w jednostkach karty (mA, %, V, obr/min).
double guideMeasure(const GuideMeter&, const sim::Simulation&, const SimBindings&);
std::string guideMeasureText(const GuideMeter&, double value);  // „12,4 mA”
std::string_view guideMeasureUnit(const GuideMeter&);

// Odczyt pokazywany na karcie: chwilowy albo (peak) największy |x| z ostatnich 0,1 s.
class GuideReading {
public:
  void push(const GuideMeter&, double timeS, double value);
  double shown() const { return shown_; }
  void clear();

private:
  std::deque<std::pair<double, double>> window_;
  double shown_ = 0;
};

}  // namespace game

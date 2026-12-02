// Geometria płytki PCB (raster 2,54 mm) i obudów części.

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/Vec2.h"
#include "sim/world/Components.h"

namespace game {

struct Level;
struct Solution;
struct PlacedPart;
struct PartType;

// Płytka PCB. Otwór (kolumna, wiersz), (0, 0) w lewym dolnym rogu.
using Hole = std::pair<int, int>;

inline constexpr double kTraceThicknessM = 35e-6;             // miedź 35 µm
inline constexpr double kTraceWidthsMm[] = {0.5, 1.0, 2.0};   // szerokości ścieżek do wyboru
// jedna skala. Raster otworów (Board::pitchM, 2,54 mm) jest i elektryczny, i rysowany; korpusy części na
// płytce mają prawdziwe wymiary (PartType::package).
inline constexpr double kHolePitchM = 0.00254;
// Rozwiązanie w starym formacie 1 na poziomie z płytką: odrzucone tym jednym komunikatem.
inline constexpr std::string_view kOldBoardSolutionError =
    "rozwiązanie zapisane dla starej płytki (oczka co 1 cm) — płytka ma teraz raster 2,54 mm i prawdziwe obudowy "
    "części; ułóż układ od nowa";

struct Board {
  double pitchM = kHolePitchM;  // raster otworów (fizyczny, do oporu ścieżek)
  int w = 0, h = 0;         // liczba otworów w poziomie i w pionie
  bool operator==(const Board&) const = default;
};

// Ścieżka miedziana: łamana po sąsiednich otworach (poziomo i pionowo). Elektrycznie przewód między otworami
// na końcach, opór ρ·L/(w·35 µm), L = (liczba otworów − 1)·raster.
struct Trace {
  int id = 0;
  std::vector<Hole> cells;
  double widthMm = 1.0;
  bool operator==(const Trace&) const = default;
};

// Odstęp otworów w świecie (raster płytki poziomu; bez płytki kHolePitchM).
float holePitch(const Level&);
// Środek płytki to środek granic poziomu.
Vec2 holeWorldPos(const Level&, Hole);
// Najbliższy otwór punktu świata; brak poza płytką (dalej niż pół rastra od skrajnych otworów) albo bez płytki.
std::optional<Hole> holeAt(const Level&, Vec2 world);
// Nóżka części na płytce: otwór (brak, poza płytką), numer nóżki w obudowie i jej zacisk (−1: bez połączenia).
struct PinHole {
  std::optional<Hole> hole;
  int pin = 0, terminal = -1;
};
// Nóżki obudowy części stojącej w otworze (pos w otworze, obrót o ćwiartki). Puste: część bez obudowy albo nie
// w otworze płytki.
std::vector<PinHole> pinHoles(const Level&, const PlacedPart&);
// Otwór pierwszej nóżki zacisku.
std::optional<Hole> terminalHole(const Level&, const PlacedPart&, int terminal);
// Otwory podłączonych nóżek: otwór -> (id części, zacisk). Nóżki poza płytką pominięte; zacisk może mieć kilka nóżek.
std::map<Hole, std::pair<int, int>> terminalHoles(const Level&, const Solution&);
// Korpus części na płytce w świecie (środek i połówki, z obrotem); brak bez płytki albo bez obudowy.
struct BodyBox {
  Vec2 center, half;
};
std::optional<BodyBox> boardBody(const Level&, const PlacedPart&);
// Obrys części do zaznaczania i nachodzenia: na płytce korpus obudowy, poza nią footprintHalf wokół pos.
BodyBox partBox(const Level&, const PlacedPart&);
// Opis nóżek do podpowiedzi: „TO-92, patrząc od strony napisu: C, B, E”. Puste: część bez obudowy.
std::string pinoutText(const PartType&);

// Ścieżki poziomu (wytrawione w płytce) i gracza razem.
std::vector<const Trace*> allTraces(const Level&, const Solution&);

double traceLengthM(const Board&, const Trace&);
double traceOhms(const Board&, const Trace&);
sim::WireParams traceWireParams(const Board&, const Trace&);

// Błędy płytki w rozwiązaniu (po polsku, puste = OK): nóżki w otworach, ścieżki po siatce, bez skrzyżowań.
std::vector<std::string> validateBoard(const Level&, const Solution&);

}  // namespace game

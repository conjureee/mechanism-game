// Powiązania części gry z obiektami symulacji i ich położenie.

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/Level.h"
#include "sim/world/Simulation.h"

namespace game {

// czy w scenie są bryły, które mogą się ruszać (części mechaniczne). Bez nich suwak grawitacji i wykresy
// energii kinetycznej, potencjalnej i prędkości nic nie pokazują.
bool hasMovingBodies(const Level&, const Solution&);

// Powiązania części i przewodów z obiektami symulacji, dla odczytów, celu i rysowania.
struct SimBindings {
  std::map<int, sim::ComponentRef> components;  // id części -> bateria, silnik, przełączniki
  std::map<int, std::string> playerPartNames;  // id części gracza -> nazwa typu (komunikat o spalonej części)
  std::set<int> fuses;                          // id części będących bezpiecznikami (cel no_damage_allow_fuses)
  std::set<int> batteries;                      // ogniwa i akumulatory (cel „zasilanie awaryjne”)
  std::set<int> supplies;                       // zasilacze DC poziomu (wyłączenie z przeciążenia to nie spalenie)
  std::set<int> radios;                        // radia poziomu (spalenie to cel, nie szkoda)
  std::map<int, sim::ComponentRef> wires;       // id przewodu -> komponent
  std::map<int, sim::ComponentRef> traces;      // id ścieżki PCB -> komponent (przewód)
  std::map<int, sim::AxleRef> axles;            // id części osiowej -> jej oś
  std::map<int, sim::BodyRef> bodies;           // id części swobodnej (kulka, ciężarek) -> ciało
  std::map<int, sim::SliderRef> sliders;        // sprężyna z płytką, tłok -> bryła na prowadnicy
  std::map<std::pair<int, int>, sim::NodeId> terminals;  // (id części, zacisk) -> węzeł
  int gearMeshCount = 0;
  // maszyny
  std::map<int, sim::BodyRef> machineBodies;          // id części -> bryła grupy (śruby, belki)
  std::map<int, Vec2> partLocal;                      // id części -> jej pos w układzie bryły
  std::map<int, std::vector<sim::PinRef>> jointPins;  // id złącza -> sworznie
};

// Położenie i kąt części w świecie. angle: obrót części (rotationQuarter, kąt belki) plus obrót bryły.
struct PartPose {
  Vec2 pos;
  float angle = 0;
};
// W biegu: część na bryle maszyny jedzie z nią, część osiowa z osią, swobodna z ciałem; reszta stoi w pos.
PartPose partPose(const sim::Simulation&, const SimBindings&, const PlacedPart&);
// W trybie budowy: pos i obrót części.
PartPose partPose(const PlacedPart&);

Vec2 terminalWorldPos(const PlacedPart&, int terminal);  // tryb budowy
// W biegu: zacisk części na bryle maszyny jedzie z bryłą; pozostałe jak w trybie budowy.
Vec2 terminalWorldPos(const sim::Simulation&, const SimBindings&, const PlacedPart&, int terminal);
// Łamana przewodu w świecie. W biegu: oba końce na jednej bryle, cała łamana jedzie sztywno z nią; końce na różnych
// bryłach, odcinek prosty między zaciskami. Bez symulacji (budowa) albo gdy nic się nie rusza: `path` przewodu.
std::vector<Vec2> wireWorldPath(const WireDef&, const sim::Simulation&, const SimBindings&, const Level&, const Solution&);
// Obszar czujnika krańcówki: nad korpusem przy rotationQuarter = 0, obracany z częścią.
sim::LimitSwitchParams limitSwitchSensor(const PlacedPart&);
// Części na prowadnicy: podstawa / prowadnica (tylko obraz) i bryła ruchoma. Wspólne dla montażu
// i rysowania, obracane z częścią (rotationQuarter: oś ruchu „w górę” części).
struct SliderGeometry {
  Vec2 baseCenter, baseHalf;  // podstawa sprężyny albo prowadnica tłoka (w układzie świata, bez obrotu)
  sim::SliderDesc slider;
};
SliderGeometry sliderGeometry(const PlacedPart&);
// Kształty jednej części osiowej względem jej osi (pivot = pos), przy kącie osi 0.
sim::AxleDesc axleShapes(const PlacedPart&);
// Czy punkt trafia w część (do zaznaczania myszą): koło dla części osiowych, obrys dla reszty.
bool partContains(const PlacedPart&, Vec2 world);

// Strzałka siły w sworzniu: punkt, kierunek i wartość w niutonach.
// Konwencja kierunku: wersor siły, którą sworzeń działa na bryłę, przy sworzniu do świata to reakcja podparcia
// (belka wisząca na sworzniu ma strzałkę w górę).
// Pęknięty sworzeń nie daje strzałki; sworzeń bez obciążenia ma newtons = 0 i też jest pomijany.
struct ForceArrow {
  Vec2 at, dir;
  float newtons = 0;
};
std::vector<ForceArrow> forceArrows(const sim::Simulation&, const SimBindings&);

// Moment reakcji silnika: strzałka styczna wokół osi silnika. newtonMeters > 0: przeciwnie do ruchu wskazówek
// zegara (kierunek odczytu `Readout::torque`). Silnik bez momentu (|M| < 1 mN·m) lub spalony jest pomijany.
struct TorqueArrow {
  Vec2 at;
  double newtonMeters = 0;
};
std::vector<TorqueArrow> torqueArrows(const sim::Simulation&, const SimBindings&, const Level&, const Solution&);

// Najsłabszy sworzeń: nieuszkodzony sworzeń o największym stosunku siły do limitu. Brak, gdy maksimum jest
// poniżej minRatio (domyślnie 5 %) albo nie ma sworzni z limitem.
struct WeakPin {
  Vec2 at;
  float ratio = 0;  // siła / limit
  int jointId = 0;
};
std::optional<WeakPin> weakestPin(const sim::Simulation&, const SimBindings&, float minRatio = 0.05f);

// Naprężenie: siła sworznia przez jego siłę zerwania (1 = pęka). Złącze: najbardziej obciążony z jego sworzni;
// belka (i każda część w złączu): najbardziej obciążone z przyległych złączy. Pęknięte sworznie pomijane.
struct StressMap {
  std::map<int, float> joints;  // id złącza -> stosunek siły do limitu
  std::map<int, float> parts;   // id części -> stosunek siły do limitu
};
StressMap stressMap(const sim::Simulation&, const SimBindings&, const Level&, const Solution&);

std::unique_ptr<sim::Simulation> buildSimulation(const Level&, const Solution&, SimBindings&);

}  // namespace game

// Typy części, kategorie i grupy palety.

#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

#include "core/Vec2.h"
#include "game/Level.h"
#include "sim/Materials.h"
#include "sim/mech/PhysicsWorld.h"
#include "sim/world/Components.h"

namespace game {

enum class PartCategory { Electric, Mechanical };
// Kategorie palety; kolejność = kolejność grup w panelu.
enum class PartGroup { Power, Conduct, Passive, Semis, Ics, Outputs };
inline constexpr int kPartGroupCount = 6;
std::string_view groupId(PartGroup);    // stały identyfikator zapisu stanu zwinięcia, np. "semis"
std::string_view groupName(PartGroup);  // nazwa w interfejsie, np. „Półprzewodniki”
// Małe litery bez polskich znaków (ą->a, ł->l, ż->z …); do wyszukiwania. Znaki spoza polskich zostają.
std::string foldPolish(std::string_view);
// Wyszukiwarka palety (i poradnika): każde słowo zapytania (bez polskich znaków i wielkich liter) występuje w nazwie,
// identyfikatorze albo słowach kluczowych typu. Puste zapytanie pasuje do wszystkiego.
struct PartType;
bool partMatchesSearch(const PartType&, std::string_view search);

enum class PartKind { Battery, Motor, Switch, LimitSwitch, Gear, Wheel, BucketWheel, Ball, Resistor, Lamp, Led, Capacitor,
                      Weight, Lever, Spring, Piston, Relay, Beam, Diode, Bjt, Mosfet, OpAmp, Regulator, Jumper,
                      Inductor, Fuse, PushButton, Bridge, AcSource, WeldContact, Radio, DcSupply, Transformer };

struct TerminalDef {
  std::string_view name;
  Vec2 offset;  // względem pos przy rotationQuarter = 0 (poza płytką: części w zwykłych rozmiarach z przewodami)
};

// obudowa części na płytce PCB. Jedna skala: oczko = raster płytki (2,54 mm), korpus w prawdziwych wymiarach.
enum class PackageStyle { Axial, DiodeAxial, Electrolytic, Led, To92, To220, Dip8, Bridge, Relay, Tact, FuseHolder,
                          TerminalBlock, Jumper, Slide, LampSocket, Transformer, MotorCan };
struct Package {
  std::string name;                          // „TO-92”, „DIP-8”…
  std::vector<std::pair<int, int>> pins;     // otwory nóżek w oczkach od otworu części (rotationQuarter = 0), nóżka 1 pierwsza
  std::vector<int> pinTerminal = {};         // zacisk każdej nóżki, −1 = niepodłączona; puste: nóżka i -> zacisk i
  PackageStyle style = PackageStyle::Axial;
  Vec2 bodyCenter{}, bodyHalf{};             // korpus w metrach względem otworu części (rotationQuarter = 0)
  std::string_view pinout = {};              // opis nóżek do podpowiedzi, np. „patrząc od strony napisu: C, B, E”
  bool operator==(const Package&) const = default;
};
// Zacisk nóżki `pin` (−1: nóżka bez połączenia).
int packagePinTerminal(const Package&, size_t pin);
// obudowa okrągła z góry (krążek kondensatora, LED, oprawka żarówki), obrys i cień są kołem, bez
// prostokątnego tła za korpusem.
bool packageIsRound(PackageStyle);
// kawałki stali „Spawarki” (weld_pieces) w układzie części: lewy stoi, prawy jest odsunięty o `gap`
// (szczelina z symulacji, ≥ 0). Przy gap = 0 czoła się stykają, kawałki nigdy na siebie nie nachodzą.
struct WeldPieceBoxes {
  Vec2 fixedCenter, movingCenter, half;
};
WeldPieceBoxes weldPieceBoxes(double gap);
// znaki przy zaciskach listwy zasilania, nóżka po nóżce: „+”, „−” albo „~” (puste, bez znaków).
// Biorą się z opisu nóżek obudowy („+, −, …”, „~, ~, …”).
std::vector<std::string> terminalMarks(const PartType&);

// Parametr części ustawiany suwakiem. Wartość w PlacedPart::params pod kluczem `key`.
struct ParamDef {
  std::string_view key, label, unit;
  double min, max, step, defaultValue;
  int decimals;  // ile miejsc po przecinku pokazywać
  std::vector<double> values = {};  // niepuste: tylko te wartości (szereg E12, typowe pojemności)
};

// Typ części z katalogu. Wymiary i parametry fizyczne zależne od suwaków liczą funkcje niżej.
struct PartType {
  std::string_view id, displayName;
  PartCategory category;
  bool axleMounted;  // stoi na osi w pos (koła zębate, czerpak, wał motoreduktora)
  std::vector<TerminalDef> terminals;
  Vec2 footprintHalf;  // obrys części bez parametrów rozmiaru
  double priceZl;      // cena części bez parametrów (dla sparametryzowanych liczy partPrice)
  PartKind kind = PartKind::Ball;
  sim::MotorParams motor{};  // gearmotor_*, motor_dc
  double rotorInertia = 0;   // gearmotor_*: kg·m² na wale wyjściowym
  float radius = 0;          // kulki (stały promień)
  sim::MaterialId material = sim::MaterialId::Plastic;
  std::vector<ParamDef> params;
  sim::DiodeParams diode{};  // diode_1n4007, zener_5v1
  sim::BjtParams bjt{};      // npn_bc547, pnp_bc557
  sim::MosfetParams mosfet{};  // nmos_irlz44, pmos_irf9540
  sim::OpAmpParams opamp{};    // opamp_lm358, comparator_lm393
  sim::RelayParams relay{};    // relay, contactor_12v
  bool inPalette = true;  // false: część jest w katalogu (pokazy, poziomy), ale gracz jej nie wybiera
  PartGroup group = PartGroup::Outputs;  // kategoria w palecie
  std::string_view description;          // 2-3 zdania: do czego służy i najważniejsze parametry (podpowiedź)
  std::vector<std::string_view> keywords;  // dodatkowe słowa wyszukiwania (poza nazwą i identyfikatorem)
  std::optional<Package> package = std::nullopt;  // obudowa na płytce; brak, części nie da się wlutować
};

inline constexpr float kGearModuleHalf = 0.005f;  // moduł 1 cm ⇒ r = z·0,005 m
inline constexpr float kGridStep = 0.05f;          // siatka budowy
inline constexpr double kWirePricePerM = 2.0;      // zł/m przewodu 0,5 mm²
inline constexpr double kWireCrossSectionsMm2[] = {0.25, 0.5, 1.0, 1.5, 2.5};  // przekroje w sklepie

const PartType* findPartType(std::string_view id);
std::span<const PartType> allPartTypes();

const ParamDef* findParam(const PartType&, std::string_view key);
double paramValue(const PartType&, const PlacedPart&, std::string_view key);  // domyślna, gdy brak
int gearTeeth(const PartType&, const PlacedPart&);
float gearRadius(const PartType&, const PlacedPart&);
float wheelRadius(const PartType&, const PlacedPart&);  // koło: z suwaka, kulka: stały promień
inline constexpr double kCellAaVolts = 1.5, kCellAaInternalOhms = 0.15, kCellAaCapacityAh = 0.5;
sim::BatteryParams batteryParams(const PartType&, const PlacedPart&);
double partPrice(const PartType&, const PlacedPart&);
// cewka (L z suwaka w mH), opór uzwojenia rośnie z liczbą zwojów: 0,2 Ω + 0,02 Ω/mH.
inline constexpr double kInductorBaseOhms = 0.2, kInductorOhmsPerMh = 0.02;
double inductorOhms(double millihenry);

// cewka i pętla odbiorcza radia jako płaskie zwoje kołowe o promieniu a z drutu o promieniu b.
// Indukcyjność jednego zwoju L₁ = μ₀·a·(ln(8a/b) − 2); N zwojów ciasno nawiniętych: L = N²·L₁.
double loopTurnInductance(double radiusM, double wireRadiusM);
inline constexpr double kCoilWireRadiusM = 0.25e-3;   // drut cewki 0,5 mm
inline constexpr double kRadioWireRadiusM = 0.4e-3;   // drut pętli radia 0,5 mm²
inline constexpr double kRadioInputOhms = 1.0;        // delikatne wejście odbiornika w pętli
inline constexpr double kRadioMaxTempK = 473.15;      // wejście ginie przy +180 K ponad 20 °C
inline constexpr double kRadioCoolingTauS = 0.5;      // stygnie wolno: impuls ms grzeje je adiabatycznie
// Cewka: zwoje N i pole A_c z indukcyjności i promienia karkasu (radius_cm; zwykła cewka z palety: 3 cm).
struct CoilGeometry {
  double turns, areaM2;
};
CoilGeometry coilGeometry(const PartType&, const PlacedPart&);
// Radio: pętla odbiorcza (turns, radius_cm) zwarta przez wejście o kRadioInputOhms, które spala energia e_kryt_uj.
struct RadioModel {
  double turns, areaM2, loopHenry, loopOhms, criticalJ;
  Vec2 pos;  // środek pętli: pos przesunięte o shift wzdłuż x (warianty poziomu)
};
RadioModel radioModel(const PartType&, const PlacedPart&);
// Indukcyjność wzajemna cewki i pętli radia z dipola (sim::mutualFromDipole) dla odległości ich środków; pętla
// stoi współosiowo z cewką. n zwojów pętli mnoży strumień. To przybliżenie pola dalekiego: dla dwóch współosiowych
// pętli o promieniu a w odległości r = 3a daje M o ok. 25-30 % większe od dokładnego (całki eliptyczne), bliżej więcej.
double radioMutual(const PartType& coilType, const PlacedPart& coil, const PartType& radioType, const PlacedPart& radio);
// transformator z dwóch cewek sprzężonych (k = kTransformerCoupling) na wspólnym rdzeniu. Przekładnia n
// (ratio) z suwaka 1 / 2 / 2,5: L_w = n²·L_p, opór wtórnego n²·R_p (ta sama objętość miedzi), M = k·√(L_p·L_w).
// L_p dobrane tak, by przy 50-100 Hz prąd magnesujący był mały, a rozproszenie (1 − k) nie zjadało półokresu.
// Nasycenie rdzenia pominięte.
inline constexpr double kTransformerCoupling = 0.98;
inline constexpr double kTransformerPrimaryH = 0.1, kTransformerPrimaryOhms = 0.3;
struct TransformerModel {
  double primaryH, primaryOhms, secondaryH, secondaryOhms, mutualH;
};
TransformerModel transformerModel(const PartType&, const PlacedPart&);
inline constexpr double kAcSourceOhms = 0.5;  // opór szeregowy wejścia przemiennego (transformator)
// Wartość parametru do pokazania: 4700 Ω -> „4,7 kΩ”, 1000 µF -> „1000 µF”.
std::string formatParam(const ParamDef&, double value);
double wirePricePerM(double crossSectionMm2);    // grubszy przewód, więcej miedzi, drożej
double nearestWireSection(double crossSectionMm2);  // najbliższy przekrój z kWireCrossSectionsMm2

// Zakres suwaka w danym poziomie: zakres typu przecięty z level.paramLimits["typ.klucz"].
std::pair<double, double> paramRange(const PartType&, const ParamDef&, const Level&);
double snapParam(const ParamDef&, std::pair<double, double> range, double value);  // na krok, w zakres
// Parametry nowej części: domyślne typu, dociśnięte do zakresu poziomu.
std::map<std::string, double> defaultParams(const PartType&, const Level&);

// Belka (beam_wood, beam_steel): przekrój 2 × 2 cm. pos to początek, `angle_deg` kierunek, `length` długość.
inline constexpr double kBeamSide = 0.02;           // m
inline constexpr double kBeamMinLength = 0.1;       // m
inline constexpr double kBeamMaxLength = 2.0;       // m
inline constexpr double kJointPriceZl = 0.5;        // śruba i sworzeń: cena sztuki
// Limity złączy w zestawie poziomu (Level::inventory): klucz obecny = limit sztuk, brak klucza = bez limitu.
// „anchor” liczy złącza z terenem (kotwice) bez względu na rodzaj.
inline constexpr std::string_view kInventoryBolt = "bolt";
inline constexpr std::string_view kInventoryPin = "pin";
inline constexpr std::string_view kInventoryAnchor = "anchor";
bool isJointInventoryKey(std::string_view key);
inline constexpr double kBeamJointTolerance = 0.01;  // złącze leży na belce, gdy jest bliżej niż 1 cm od jej osi
std::pair<Vec2, Vec2> beamEnds(const PlacedPart&);  // początek i koniec belki w świecie
// Masa części przykręcanej do podwozia [kg]: z gęstości materiału i obrysu (belka: ρ·0,02²·długość),
// akumulator 2,5 kg przy 12 V skalowane liniowo z napięciem.
double partMass(const PartType&, const PlacedPart&);
// Siła [N], po której przekroczeniu sworzeń pęka; decyduje słabszy materiał (b == nullptr: złącze ze światem).
double pinBreakForce(const PartType& a, const PartType* b);

inline constexpr float kSamePivot = 1e-3f;      // części osiowe bliżej niż 1 mm stoją na jednej osi
inline constexpr float kMeshTolerance = 1e-3f;  // koła zazębione: |odległość − (r₁ + r₂)| ≤ 1 mm

// Obrót o rotationQuarter·90° przeciwnie do ruchu wskazówek zegara.
Vec2 rotateQuarter(Vec2 v, int rotationQuarter);
Vec2 rotatedFootprintHalf(const PartType&, int rotationQuarter);  // bez parametrów rozmiaru
Vec2 footprintHalf(const PartType&, const PlacedPart&);           // z parametrami i obrotem

// Zgodność wsteczna: gear_z10 -> gear{teeth:10}, battery_12v -> battery{voltage:12}, wheel_rubber_r10 ->
// wheel{radius:0,1}. Zwraca true, gdy część została przepisana.
bool normalizeLegacyPart(PlacedPart&);
std::string normalizeLegacyTypeId(std::string_view id);

}  // namespace game

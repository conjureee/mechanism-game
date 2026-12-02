// Wspólne kolory i pomocnicze plików render/Scene*.cpp (render::scene).

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <vector>

#include "core/EnergyStyle.h"
#include "core/Units.h"
#include "game/Assembly.h"
#include "game/Board.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"
#include "render/SceneRenderer.h"

namespace render::scene {

// --- paleta kolorów ---
inline constexpr Color kBrass{198, 160, 84};
inline constexpr Color kBrassDark{150, 116, 54};
inline constexpr Color kSteel{170, 178, 188};
inline constexpr Color kSteelDark{86, 92, 102};
inline constexpr Color kHole{24, 27, 31};
inline constexpr Color kWood{184, 136, 82};
inline constexpr Color kRubber{46, 46, 50};
inline constexpr Color kMotor{54, 98, 160};
inline constexpr Color kMotorHot{226, 92, 44};
inline constexpr Color kCharred{42, 38, 36};
inline constexpr Color kBattery{42, 46, 54};
inline constexpr Color kBatteryBand{224, 158, 46};
// ogniwo AA jak prawdziwa bateria, walec w koszulce, stalowy czubek „+” i nadruk „1,5 V”
inline constexpr Color kCellWrap{46, 140, 92};
inline constexpr Color kCellWrapLight{120, 200, 150};  // odblask walca u góry
inline constexpr Color kCellWrapDark{24, 82, 52};      // cień walca u dołu
inline constexpr Color kCellPrint{240, 240, 232};
// czytelność, ciemna obwódka zacisków i nóżek, grubsza krawędź obudów na płytce, większe części poza płytką
inline constexpr Color kOutlineDark{12, 13, 16, 235};
// pasek zapasu energii nad źródłem: liczby i progi z core/EnergyStyle.h, te same co w podpowiedzi (ui::palette::kEnergy*)
inline constexpr Color energyColor(const Rgb& c) { return {c[0], c[1], c[2]}; }
inline constexpr Color kPlus{220, 70, 60};
inline constexpr Color kMinusCap{88, 94, 104};
inline constexpr Color kSign{232, 232, 228};
inline constexpr Color kSwitchBody{82, 88, 98};
inline constexpr Color kTerminal{224, 188, 98};
inline constexpr Color kPin{22, 24, 28};
inline constexpr Color kForceArrow{226, 190, 110};  // strzałki sił i momentu: te same liczby co ui::palette::kBrassLight (render nie zna ImGui)
inline constexpr Color kInsulation{108, 124, 148};
inline constexpr Color kInsulationHot{236, 120, 48};
inline constexpr Color kCurrent{120, 210, 255, 170};
inline constexpr Color kGoal{60, 180, 90, 40};
inline constexpr Color kGoalEdge{90, 210, 120, 150};
inline constexpr Color kGoalGlow{70, 220, 110, 90};
inline constexpr Color kSensorIdle{240, 210, 80, 40};
inline constexpr Color kSensorGlow{255, 220, 90, 110};
inline constexpr Color kNo{90, 200, 120};
inline constexpr Color kNc{220, 90, 80};
inline constexpr Color kBurntMark{236, 56, 48};          // czerwony znak „✕” nad spaloną częścią…
inline constexpr Color kBurntMarkEdge{20, 20, 22, 230};  // …z ciemną obwódką, czytelny na laminacie i na tle

inline constexpr double kMotorHotStartK = 333.15;  // 60 °C: obudowa zaczyna czerwienieć…
inline constexpr double kMotorHotFullK = 393.15;   // …120 °C: granica uzwojenia
inline constexpr double kWireGlowStartK = 313.15;  // 40 °C: przewód zaczyna się żarzyć…
inline constexpr double kWireGlowFullK = 413.15;   // …140 °C: pełna poświata (przepalenie przy 150 °C)

// płytka PCB: laminat, pola lutownicze, ścieżki miedziane, lut nóżek
inline constexpr Color kBoardLaminate{34, 86, 58};
inline constexpr Color kBoardEdge{22, 58, 40};
inline constexpr Color kPad{186, 150, 92};
inline constexpr Color kCopperTrace{206, 128, 62};
inline constexpr Color kSolder{196, 200, 206};
// obudowy na płytce w prawdziwych wymiarach
inline constexpr Color kPackageBlack{36, 37, 41};
inline constexpr Color kPackageOutline{226, 190, 110, 230};  // obrys korpusu od spodu: mosiądz jak ui::palette::kBrassLight
inline constexpr Color kTerminalBlockBody{44, 118, 186};
inline constexpr Color kTactBody{58, 60, 66};
inline constexpr Color kFuseGlass{214, 226, 236, 110};
inline constexpr Color kDipNotch{18, 19, 22};
inline constexpr Color kElectrolyticStripe{176, 188, 214};

inline constexpr Color kWeightSteel{120, 128, 138};
inline constexpr Color kCopperCoil{184, 115, 51};
inline constexpr Color kRelayCase{64, 74, 96, 225};

inline constexpr float kBeamHoleStep = 0.05f;    // otwory belki co 5 cm (siatka złączy)
inline constexpr float kBeamHoleRadius = 0.004f;

// Połowy wymiarów bryły z osią ruchu `axis` (obrót o ćwierć obrotu zamienia szerokość z wysokością).
inline Vec2 rotatedHalf(Vec2 half, Vec2 axis) { return std::abs(axis.x) > 0.5f ? Vec2{half.y, half.x} : half; }

inline constexpr Color kResistorBody{214, 190, 150};
inline constexpr Color kLampGlow{255, 196, 110};
inline constexpr Color kLedRed{170, 36, 34};
inline constexpr Color kLedLit{255, 80, 64};
inline constexpr Color kCapacitorBody{40, 60, 110};
inline constexpr Color kDiodeBody{40, 40, 44};      // 1N4007: czarna obudowa z szarym paskiem katody
inline constexpr Color kDiodeBand{200, 204, 210};
inline constexpr Color kZenerGlass{214, 120, 60};   // Zener: pomarańczowe szkło z czarnym paskiem
inline constexpr Color kNMark{200, 204, 210};       // tranzystory: czarna obudowa, nadruk szary (NPN, kanał N)
inline constexpr Color kPMark{120, 160, 220};       //   albo niebieski (PNP, kanał P)
inline constexpr Color kComparatorMark{120, 200, 140};  // DIP-8: nadruk szary (LM358) albo zielony (LM393)
inline constexpr Color kRegulatorMark{224, 188, 98};    // 7805: złoty nadruk na obudowie TO-220

// Kod paskowy rezystora: dwie cyfry, mnożnik (złoty = ×0,1), tolerancja 5% (złoty).
inline std::array<Color, 4> resistorBands(double ohms) {
  constexpr Color kDigits[] = {{20, 20, 22},  {120, 70, 30},  {200, 40, 40},  {230, 120, 30},  {230, 200, 40},
                               {40, 150, 60}, {40, 80, 200},  {140, 60, 180}, {130, 130, 130}, {240, 240, 240}};
  constexpr Color kGold{200, 160, 60};
  const int exponent = static_cast<int>(std::floor(std::log10(std::max(ohms, 1.0)) + 1e-9)) - 1;
  const int digits = std::clamp(static_cast<int>(std::lround(ohms / std::pow(10.0, exponent))), 10, 99);
  const Color multiplier = exponent < 0 ? kGold : kDigits[std::min(exponent, 9)];
  return {kDigits[digits / 10], kDigits[digits % 10], multiplier, kGold};
}

inline Color mix(Color a, Color b, float t) {
  t = std::clamp(t, 0.f, 1.f);
  const auto m = [t](uint8_t x, uint8_t y) { return static_cast<uint8_t>(x + (y - x) * t); };
  return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

inline Color withAlpha(Color c, float alpha) {
  c.a = static_cast<uint8_t>(std::clamp(alpha, 0.f, 1.f) * 255.f);
  return c;
}

// Kolor elementu; duch (tint) rysuje się jednym kolorem.
struct Paint {
  Renderer2D& r;
  std::optional<Color> tint;
  Color operator()(Color base) const { return tint ? *tint : base; }
};

inline std::optional<sim::Readout> readoutOf(const SceneView* v, int partId) {
  if (v == nullptr || v->sim == nullptr) return std::nullopt;
  const auto it = v->bindings->components.find(partId);
  if (it == v->bindings->components.end()) return std::nullopt;
  return v->sim->readout(it->second);
}

inline Color motorColor(const std::optional<sim::Readout>& ro) {
  if (!ro) return kMotor;
  if (ro->broken) return kCharred;
  return mix(kMotor, kMotorHot,
             static_cast<float>((ro->temperatureK - kMotorHotStartK) / (kMotorHotFullK - kMotorHotStartK)));
}

inline void outline(Renderer2D& r, Vec2 c, Vec2 half, float width, Color color, float angle = 0.f) {
  const Vec2 a = half * -1.f, b = half;
  const Vec2 p0 = c + Vec2{a.x, a.y}.rotated(angle), p1 = c + Vec2{b.x, a.y}.rotated(angle);
  const Vec2 p2 = c + Vec2{b.x, b.y}.rotated(angle), p3 = c + Vec2{a.x, b.y}.rotated(angle);
  r.line(p0, p1, width, color);
  r.line(p1, p2, width, color);
  r.line(p2, p3, width, color);
  r.line(p3, p0, width, color);
}

// Poza części na ekranie: w biegu z symulacji (bryła maszyny, oś, ciało), w budowie pos i obrót części.
// `turn` to obrót ponad obrót z trybu budowy (rotationQuarter, kąt belki): kąt bryły albo osi.
struct Pose {
  Vec2 pos;
  float turn = 0.f;
};

inline Pose poseOf(const SceneView* v, const game::PlacedPart& p) {
  if (v == nullptr || v->sim == nullptr) return {p.pos, 0.f};
  const game::PartPose live = game::partPose(*v->sim, *v->bindings, p);
  return {live.pos, live.angle - game::partPose(p).angle};
}

inline Vec2 terminalAt(const SceneView* v, const game::PlacedPart& p, int terminal) {
  return v == nullptr || v->sim == nullptr ? game::terminalWorldPos(p, terminal)
                                           : game::terminalWorldPos(*v->sim, *v->bindings, p, terminal);
}

inline Color terrainColor(sim::MaterialId m) {
  switch (m) {
    case sim::MaterialId::Wood: return {156, 112, 66};
    case sim::MaterialId::Steel: return {130, 138, 148};
    default: return {112, 116, 124};
  }
}

// Belka ma kolor materiału z palety części: drewno jak koło dźwigni, stal jak wał; inne jak teren.
inline Color beamColor(sim::MaterialId m) {
  return m == sim::MaterialId::Wood ? kWood : m == sim::MaterialId::Steel ? kSteel : terrainColor(m);
}

// Sześciokąt foremny o promieniu opisanym `radius`: trzy prostokąty obrócone co 60° (rysuje się też w cieniu).
inline void hexagon(Renderer2D& r, Vec2 c, float radius, float angle, Color color) {
  for (int k = 0; k < 3; ++k) {
    r.box(c, {radius * 0.5f, radius * 0.8660254f}, angle + static_cast<float>(k * kPi / 3.0), color);
  }
}

// Łożysko na osi: stalowy pierścień, czop i klin, który pokazuje obrót.
inline void drawBearing(Renderer2D& r, Vec2 c, float angle, std::optional<Color> tint) {
  const Paint paint{r, tint};
  r.ring(c, 0.0095f, 0.0035f, paint(kSteel));
  r.circle(c, 0.006f, paint(kSteelDark), angle);
  r.box(c + Vec2{0.0035f, 0.f}.rotated(angle), {0.0025f, 0.0012f}, angle, paint(kPin));
}

inline void drawGear(Renderer2D& r, Vec2 c, int teeth, float angle, std::optional<Color> tint) {
  const Paint paint{r, tint};
  const float pitch = teeth * game::kGearModuleHalf;
  const float root = pitch - 1.1f * 2.f * game::kGearModuleHalf;
  r.gear(c, pitch, teeth, angle, paint(kBrass));
  const float hub = std::clamp(root * 0.3f, 0.012f, 0.022f);
  const float web = root * 0.8f;
  if (web > hub + 0.012f) {  // zagłębiona tarcza, w dużych kołach otwory odciążające
    r.circle(c, web, paint(kBrassDark), angle);
    if (web > 0.05f) {  // im większe koło, tym więcej otworów, ale nie większych niż pozwala rozstaw
      const int holes = std::clamp(teeth / 6, 5, 12);
      const float ring = (web + hub) * 0.5f;
      const float holeR = std::min((web - hub) * 0.3f, static_cast<float>(2.0 * kPi) * ring / holes * 0.32f);
      for (int k = 0; k < holes; ++k) {
        const float a = angle + static_cast<float>(2.0 * kPi * k / holes);
        r.circle(c + Vec2{ring, 0.f}.rotated(a), holeR, paint(kHole));
      }
    }
  }
  r.circle(c, hub, paint(kBrass), angle);
  drawBearing(r, c, angle, tint);
}

inline void drawMotorBody(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, Pose pose, Color body,
                   std::optional<Color> tint) {
  const Paint paint{r, tint};
  const Vec2 half = game::footprintHalf(t, p);
  if (t.id == "motor_dc") {  // mały silnik: stalowa puszka z plastikową pokrywą, wał z przodu, zaciski + i −
    const auto at = [&](float x, float y) { return pose.pos + Vec2{x * half.x, y * half.y}.rotated(pose.turn); };
    r.box(at(0.f, 0.f), {half.x * 0.78f, half.y * 0.9f}, pose.turn, paint(kSteel), half.y * 0.6f);
    r.box(at(-0.8f, 0.f), {half.x * 0.12f, half.y * 0.75f}, pose.turn, paint(mix(body, kHole, 0.2f)),
          0.003f);  // pokrywa szczotek, kolor stanu silnika
    r.box(at(0.92f, 0.f), {half.x * 0.12f, 0.0015f}, pose.turn, paint(kSteelDark));  // wał
    // znaki tuż nad zaciskami (zaciski u dołu obudowy); tarcza obrotu z nakładki zostaje na środku puszki
    for (size_t i = 0; i < t.terminals.size() && i < 2; ++i) {
      const Vec2 term = t.terminals[i].offset;
      const Vec2 mark = pose.pos + Vec2{term.x, term.y + 0.016f}.rotated(pose.turn);
      const Color c = i == 0 ? Color{220, 60, 50} : kSign;
      r.box(mark, {0.0035f, 0.0012f}, pose.turn, paint(c));
      if (i == 0) r.box(mark, {0.0012f, 0.0035f}, pose.turn, paint(c));
    }
    return;
  }
  r.box(pose.pos, half, pose.turn, paint(body), 0.008f);
  const Color fin = mix(body, kPin, 0.45f);
  for (int i = -1; i <= 1; ++i) {  // żebra chłodzące po bokach
    for (float side : {-1.f, 1.f}) {
      r.box(pose.pos + Vec2{side * half.x * 0.62f, i * half.y * 0.38f}.rotated(pose.turn), {half.x * 0.24f, 0.0016f},
            pose.turn, paint(fin));
    }
  }
}

// Silnik stoi za kołem na swoim wale, obrys obudowy i wał rysujemy nad kołami, żeby było go widać.
inline void drawMotorOverlay(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, Pose pose, float angle,
                      Color body, std::optional<Color> tint) {
  const Paint paint{r, tint};
  outline(r, pose.pos, game::footprintHalf(t, p), 0.0022f, paint(withAlpha(mix(body, kSign, 0.3f), 0.6f)),
          pose.turn);
  r.circle(pose.pos, 0.011f, paint(mix(body, kSign, 0.15f)), angle);
  r.box(pose.pos + Vec2{0.0055f, 0.f}.rotated(angle), {0.0045f, 0.0017f}, angle, paint(kSign));
  r.circle(pose.pos, 0.0035f, paint(kSteelDark));
}

// Części osiowe obracają się razem z osią; `angle` to kąt części (osi albo bryły, z fazą zębów dla kół zębatych),
// `pose`, jej miejsce (oś w biegu leży tam, gdzie ją niesie nośnik).
inline void drawAxlePart(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, Pose pose, float angle,
                  std::optional<Color> tint, const SceneView* v) {
  const Paint paint{r, tint};
  const Vec2 at = pose.pos;
  switch (t.kind) {
    case game::PartKind::Motor:
      drawMotorBody(r, p, t, pose, motorColor(readoutOf(v, p.id)), tint);
      break;
    case game::PartKind::Gear:
      drawGear(r, at, game::gearTeeth(t, p), angle, tint);
      break;
    case game::PartKind::Wheel: {
      const float radius = game::wheelRadius(t, p);
      r.circle(at, radius, paint(kRubber), angle);
      r.circle(at, radius * 0.7f, paint(kSteel), angle);
      for (int k = 0; k < 5; ++k) {
        const Vec2 dir = Vec2{radius * 0.62f, 0.f}.rotated(angle + static_cast<float>(2.0 * kPi * k / 5));
        r.line(at, at + dir, 0.005f, paint(kSteelDark));
      }
      drawBearing(r, at, angle, tint);
      break;
    }
    case game::PartKind::Lever: {
      for (const sim::AxleBox& b : game::axleShapes(p).boxes) {
        r.box(at + b.offset.rotated(angle), b.halfExtents, b.angle + angle, paint(kWood), 0.004f);
      }
      r.circle(at, 0.016f, paint(kSteel), angle);
      drawBearing(r, at, angle, tint);
      break;
    }
    case game::PartKind::BucketWheel: {
      for (const sim::AxleBox& b : game::axleShapes(p).boxes) {
        r.box(at + b.offset.rotated(angle), b.halfExtents, b.angle + angle,
              paint(kWood));
      }
      r.circle(at, 0.02f, paint(kSteel), angle);
      drawBearing(r, at, angle, tint);
      break;
    }
    default:
      break;
  }
}

// część na płytce, obudowa w prawdziwych wymiarach (oczko 2,54 mm) z oznaczeniami: paski rezystora, pasek
// katody, pas „−” elektrolitu, ścięcie LED, płaska strona TO-92, wypustka TO-220, wcięcie DIP-8, znaki mostka.
// Od spodu (bottom) tylko blady obrys korpusu, ścieżki i luty są wtedy na wierzchu.
// render/ScenePackage.cpp: część w obudowie na płytce (widok z góry albo od spodu).
void drawPackage(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, const game::Level& level,
                 const SceneView* v, std::optional<Color> tint, bool bottom);
// render/ScenePart.cpp: część poza płytką.
void drawPart(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, const SceneView* v,
              std::optional<Color> tint, const game::StressMap* stress = nullptr);

}  // namespace render::scene

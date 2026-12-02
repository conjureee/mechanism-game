// Wspólne pomocnicze paneli ImGui (ui::panel).

#pragma once

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/Format.h"
#include "core/Units.h"
#include "game/Board.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "ui/Panels.h"
#include "ui/Plots.h"
#include "ui/Theme.h"

namespace ui::panel {

inline constexpr ImVec4 kErrorColor = palette::kError;

inline float g_controlsBottom = 0.f;  // dolna krawędź okna biegu (px), dla okna wykresów

inline int g_pickedSolution = 0;      // rodzina z ostatniego Command::PickSolution
inline float g_scale = 1.f;  // skala interfejsu; wymiary paneli podawane dla 1080 px wysokości
inline float px(float v) { return v * g_scale; }

// panel o stałej szerokości dopasowuje wysokość do treści, ale nie wychodzi poza okno gry, dłuższa
// treść (podpowiedzi, wyjaśnienie rozwiązania, długa paleta) przewija się z widocznym paskiem.
inline void fitPanelHeight(float width, float topY) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float maxH = std::max(px(120.f), vp->WorkPos.y + vp->WorkSize.y - px(12.f) - topY);
  ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
  ImGui::SetNextWindowSizeConstraints({width, 0.f}, {width, maxH});
}

inline std::string value(double v, int decimals, const char* unit) {
  return formatDecimal(v, decimals) + " " + unit;
}

inline void line(const char* label, const std::string& text) {
  ImGui::TextDisabled("%s", label);
  ImGui::SameLine(px(110.f));
  ImGui::TextUnformatted(text.c_str());
}

// Etykieta po lewej, pole od kolumny wartości, tak jak wiersze line().
inline void fieldLabel(const char* label, float column = 110.f) {
  ImGui::TextDisabled("%s", label);
  ImGui::SameLine(px(column));
  ImGui::SetNextItemWidth(-1.f);
}

inline std::string paramText(const game::ParamDef& def, double v) { return game::formatParam(def, v); }

// Suwak parametru części: chodzi po krokach ParamDef w zakresie `range`, wartość z przecinkiem
// dziesiętnym (format ImGui bez „%” pokazuje gotowy tekst). Zwraca true przy zmianie.
inline bool stepSlider(const char* id, const game::ParamDef& def, std::pair<double, double> range, double& v) {
  // możliwe wartości w zakresie: lista (E12, pojemności) albo siatka kroku
  std::vector<double> options;
  if (!def.values.empty()) {
    for (double x : def.values) {
      if (x >= range.first - 1e-9 && x <= range.second + 1e-9) options.push_back(x);
    }
  } else {
    const double lo = game::snapParam(def, range, range.first);
    const double hi = game::snapParam(def, range, range.second);
    const int steps = static_cast<int>(std::lround((hi - lo) / def.step));
    for (int i = 0; i <= steps; ++i) options.push_back(lo + i * def.step);
  }
  if (options.empty()) options.push_back(game::snapParam(def, range, v));
  const double current = game::snapParam(def, range, v);
  int index = 0;
  for (int i = 0; i < static_cast<int>(options.size()); ++i) {
    if (std::abs(options[i] - current) < std::abs(options[index] - current)) index = i;
  }
  if (!ImGui::SliderInt(id, &index, 0, static_cast<int>(options.size()) - 1, paramText(def, options[index]).c_str(),
                        ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
    return false;
  }
  v = options[static_cast<size_t>(index)];
  return true;
}

// --- miniatury w paletach: te same kolory co części na scenie ---
enum class Icon { Select, Terrain, Goal, Wire, Battery, Motor, MotorCan, Switch, LimitSwitch, Gear, Wheel, Bucket, BallWood, BallSteel,
                  Resistor, Lamp, Led, Capacitor, Weight, Lever, Spring, Piston, Relay, Diode, Zener, Npn, Pnp, Nmos, Pmos, OpAmp, Comparator, Regulator,
                  Inductor, Transformer, Fuse, PushButton, Bridge, AcSource, DcSupply };

inline Icon iconFor(const game::PartType& t) {
  switch (t.kind) {
    case game::PartKind::Battery: return Icon::Battery;
    case game::PartKind::Motor: return t.id == "motor_dc" ? Icon::MotorCan : Icon::Motor;
    case game::PartKind::Switch: return Icon::Switch;
    case game::PartKind::LimitSwitch: return Icon::LimitSwitch;
    case game::PartKind::Gear: return Icon::Gear;
    case game::PartKind::Wheel: return Icon::Wheel;
    case game::PartKind::BucketWheel: return Icon::Bucket;
    case game::PartKind::Ball: return t.material == sim::MaterialId::Steel ? Icon::BallSteel : Icon::BallWood;
    case game::PartKind::Resistor: return Icon::Resistor;
    case game::PartKind::Lamp: return Icon::Lamp;
    case game::PartKind::Led: return Icon::Led;
    case game::PartKind::Capacitor: return Icon::Capacitor;
    case game::PartKind::Diode: return t.diode.zenerVolts > 0.0 ? Icon::Zener : Icon::Diode;
    case game::PartKind::Bjt: return t.bjt.pnp ? Icon::Pnp : Icon::Npn;
    case game::PartKind::Mosfet: return t.mosfet.pChannel ? Icon::Pmos : Icon::Nmos;
    case game::PartKind::OpAmp: return t.opamp.comparatorHysteresisV > 0.0 ? Icon::Comparator : Icon::OpAmp;
    case game::PartKind::Regulator: return Icon::Regulator;
    case game::PartKind::Weight: return Icon::Weight;
    case game::PartKind::Lever: return Icon::Lever;
    case game::PartKind::Spring: return Icon::Spring;
    case game::PartKind::Piston: return Icon::Piston;
    case game::PartKind::Relay: return Icon::Relay;
    case game::PartKind::Beam: return Icon::Select;  // belek nie ma w palecie
    case game::PartKind::Jumper: return Icon::Wire;   // zworka to kawałek drutu nad płytką
    case game::PartKind::Inductor: return Icon::Inductor;
    case game::PartKind::Transformer: return Icon::Transformer;
    case game::PartKind::Fuse: return Icon::Fuse;
    case game::PartKind::PushButton: return Icon::PushButton;
    case game::PartKind::Bridge: return Icon::Bridge;
    case game::PartKind::AcSource: return Icon::AcSource;
    case game::PartKind::DcSupply: return Icon::DcSupply;
    case game::PartKind::WeldContact:
    case game::PartKind::Radio: return Icon::Select;  // części poziomu, nie ma ich w palecie
  }
  return Icon::Select;
}

// Kolor miniatury; GetColorU32 uwzględnia przygaszenie wyłączonego wiersza (style.Alpha).
inline ImU32 col(int r, int g, int b, float a = 1.f) { return ImGui::GetColorU32(ImVec4{r / 255.f, g / 255.f, b / 255.f, a}); }

// Ikona w kwadracie o środku c i połowie boku h (piksele ekranu).
inline void drawIcon(ImDrawList* dl, ImVec2 c, float h, Icon icon) {
  const auto at = [&](float x, float y) { return ImVec2{c.x + x * h, c.y + y * h}; };
  const ImU32 dark = col(22, 24, 28), steel = col(170, 178, 188), brass = ImGui::GetColorU32(palette::kBrass);
  const float w = std::max(1.f, h * 0.14f);
  switch (icon) {
    case Icon::Select:
      dl->AddTriangleFilled(at(-0.45f, -0.75f), at(-0.45f, 0.55f), at(0.55f, 0.15f), col(220, 220, 216));
      break;
    case Icon::Terrain:
      dl->AddRectFilled(at(-0.85f, -0.35f), at(0.85f, 0.45f), col(112, 116, 124), h * 0.12f);
      break;
    case Icon::Goal:
      dl->AddRectFilled(at(-0.8f, -0.5f), at(0.8f, 0.5f), col(60, 180, 90, 0.35f));
      dl->AddRect(at(-0.8f, -0.5f), at(0.8f, 0.5f), col(90, 210, 120), 0.f, 0, w);
      break;
    case Icon::Wire:
      dl->AddBezierCubic(at(-0.85f, -0.3f), at(-0.3f, 0.7f), at(0.3f, 0.7f), at(0.85f, -0.3f), col(108, 124, 148), w * 1.6f);
      dl->AddCircleFilled(at(-0.85f, -0.3f), w * 1.4f, col(224, 188, 98));
      dl->AddCircleFilled(at(0.85f, -0.3f), w * 1.4f, col(224, 188, 98));
      break;
    case Icon::Battery:
      dl->AddRectFilled(at(-0.85f, -0.4f), at(0.85f, 0.55f), col(42, 46, 54), h * 0.15f);
      dl->AddRectFilled(at(-0.75f, 0.12f), at(0.75f, 0.4f), col(224, 158, 46), h * 0.06f);
      dl->AddRectFilled(at(-0.65f, -0.6f), at(-0.3f, -0.4f), col(220, 70, 60));
      dl->AddRectFilled(at(0.3f, -0.6f), at(0.65f, -0.4f), col(88, 94, 104));
      break;
    case Icon::Motor:
      dl->AddRectFilled(at(-0.75f, -0.75f), at(0.75f, 0.75f), col(54, 98, 160), h * 0.2f);
      dl->AddCircleFilled(c, h * 0.32f, col(200, 210, 222));
      dl->AddCircleFilled(c, h * 0.12f, dark);
      break;
    case Icon::MotorCan:  // mały silnik w puszce z boku: stalowy płaszcz, niebieska pokrywa, wał, blaszki
      dl->AddRectFilled(at(-0.55f, -0.75f), at(0.55f, 0.45f), col(196, 202, 210), h * 0.18f);
      dl->AddRectFilled(at(-0.5f, 0.35f), at(0.5f, 0.65f), col(54, 98, 160), h * 0.05f);
      dl->AddRectFilled(at(-0.07f, -0.98f), at(0.07f, -0.75f), dark);
      dl->AddLine(at(-0.3f, 0.65f), at(-0.3f, 0.95f), col(184, 115, 51), w * 1.2f);
      dl->AddLine(at(0.3f, 0.65f), at(0.3f, 0.95f), col(184, 115, 51), w * 1.2f);
      break;
    case Icon::Switch:
      dl->AddRectFilled(at(-0.85f, 0.1f), at(0.85f, 0.55f), col(82, 88, 98), h * 0.1f);
      dl->AddLine(at(-0.6f, 0.1f), at(0.5f, -0.55f), steel, w * 1.4f);
      dl->AddCircleFilled(at(-0.6f, 0.1f), w * 1.5f, steel);
      break;
    case Icon::LimitSwitch:
      dl->AddRectFilled(at(-0.75f, -0.05f), at(0.75f, 0.6f), col(82, 88, 98), h * 0.1f);
      dl->AddLine(at(-0.5f, -0.05f), at(0.55f, -0.5f), steel, w * 1.2f);
      dl->AddCircleFilled(at(0.55f, -0.5f), w * 1.8f, steel);
      dl->AddCircleFilled(at(0.f, 0.28f), w * 1.3f, col(90, 200, 120));
      break;
    case Icon::Gear:
      for (int k = 0; k < 10; ++k) {
        const float a = k * 6.2831853f / 10.f;
        dl->AddLine(c, ImVec2{c.x + std::cos(a) * h * 0.92f, c.y + std::sin(a) * h * 0.92f}, brass, h * 0.26f);
      }
      dl->AddCircleFilled(c, h * 0.7f, brass);
      dl->AddCircleFilled(c, h * 0.42f, col(150, 116, 54));
      dl->AddCircleFilled(c, h * 0.16f, steel);
      break;
    case Icon::Wheel:
      dl->AddCircleFilled(c, h * 0.9f, col(46, 46, 50));
      dl->AddCircleFilled(c, h * 0.6f, steel);
      dl->AddCircleFilled(c, h * 0.18f, dark);
      break;
    case Icon::Bucket:
      dl->AddLine(c, at(0.f, 0.75f), col(184, 136, 82), w * 1.6f);
      dl->AddRectFilled(at(-0.6f, 0.45f), at(0.25f, 0.85f), col(184, 136, 82), h * 0.05f);
      dl->AddCircleFilled(c, h * 0.22f, steel);
      break;
    case Icon::BallWood:
      dl->AddCircleFilled(c, h * 0.62f, col(184, 136, 82));
      break;
    case Icon::BallSteel:
      dl->AddCircleFilled(c, h * 0.62f, steel);
      dl->AddCircleFilled(at(-0.2f, -0.22f), h * 0.18f, col(240, 242, 246));
      break;
    case Icon::Resistor:
      dl->AddLine(at(-0.95f, 0.f), at(0.95f, 0.f), steel, w);
      dl->AddRectFilled(at(-0.55f, -0.3f), at(0.55f, 0.3f), col(214, 190, 150), h * 0.2f);
      dl->AddRectFilled(at(-0.35f, -0.3f), at(-0.22f, 0.3f), col(200, 40, 40));
      dl->AddRectFilled(at(-0.08f, -0.3f), at(0.05f, 0.3f), col(140, 60, 180));
      dl->AddRectFilled(at(0.22f, -0.3f), at(0.35f, 0.3f), col(120, 70, 30));
      break;
    case Icon::Lamp:
      dl->AddRectFilled(at(-0.25f, 0.45f), at(0.25f, 0.85f), steel, h * 0.05f);
      dl->AddCircleFilled(at(0.f, -0.1f), h * 0.58f, col(255, 214, 140));
      dl->AddCircle(at(0.f, -0.1f), h * 0.58f, col(255, 244, 210), 0, w);
      break;
    case Icon::Led:
      dl->AddLine(at(-0.2f, 0.3f), at(-0.2f, 0.9f), steel, w);
      dl->AddLine(at(0.2f, 0.3f), at(0.2f, 0.9f), steel, w);
      dl->AddRectFilled(at(-0.45f, 0.f), at(0.45f, 0.35f), col(210, 50, 45), h * 0.05f);
      dl->AddCircleFilled(at(0.f, 0.f), h * 0.45f, col(230, 70, 60));
      break;
    case Icon::Diode:
    case Icon::Zener: {  // obudowa osiowa z paskiem katody po prawej (zacisk K)
      const bool zenerIcon = icon == Icon::Zener;
      dl->AddLine(at(-0.95f, 0.f), at(0.95f, 0.f), steel, w);
      dl->AddRectFilled(at(-0.5f, -0.28f), at(0.5f, 0.28f), zenerIcon ? col(214, 120, 60) : col(40, 40, 44), h * 0.12f);
      dl->AddRectFilled(at(0.22f, -0.28f), at(0.36f, 0.28f), zenerIcon ? col(40, 40, 44) : col(200, 204, 210));
      break;
    }
    case Icon::Npn:
    case Icon::Pnp: {  // TO-92: trzy nóżki w dół, czarny półwalec, nadruk szary (NPN) albo niebieski (PNP)
      for (const float x : {-0.35f, 0.f, 0.35f}) dl->AddLine(at(x, 0.2f), at(x, 0.95f), steel, w);
      dl->AddRectFilled(at(-0.55f, -0.75f), at(0.55f, 0.35f), col(40, 40, 44), h * 0.45f, ImDrawFlags_RoundTop);
      const bool pnpIcon = icon == Icon::Pnp;
      dl->AddRectFilled(at(-0.35f, 0.f), at(0.35f, 0.12f), pnpIcon ? col(120, 160, 220) : col(200, 204, 210));
      break;
    }
    case Icon::OpAmp:
    case Icon::Comparator: {  // DIP-8: pięć nóżek w dół, czarna obudowa z wycięciem, nadruk szary albo zielony
      for (const float x : {-0.7f, -0.35f, 0.f, 0.35f, 0.7f}) dl->AddLine(at(x, 0.2f), at(x, 0.8f), steel, w);
      dl->AddRectFilled(at(-0.9f, -0.5f), at(0.9f, 0.3f), col(40, 40, 44), h * 0.06f);
      dl->AddCircleFilled(at(-0.9f, -0.1f), h * 0.14f, dark);
      const bool comparatorIcon = icon == Icon::Comparator;
      dl->AddRectFilled(at(-0.5f, -0.15f), at(0.6f, -0.05f), comparatorIcon ? col(120, 200, 140) : col(200, 204, 210));
      break;
    }
    case Icon::Regulator:  // TO-220 jak MOSFET, złoty nadruk
      for (const float x : {-0.4f, 0.f, 0.4f}) dl->AddLine(at(x, 0.3f), at(x, 0.95f), steel, w);
      dl->AddRectFilled(at(-0.6f, -0.9f), at(0.6f, -0.3f), steel, h * 0.06f);
      dl->AddCircleFilled(at(0.f, -0.6f), h * 0.14f, dark);
      dl->AddRectFilled(at(-0.6f, -0.3f), at(0.6f, 0.4f), col(40, 40, 44), h * 0.06f);
      dl->AddRectFilled(at(-0.4f, 0.f), at(0.4f, 0.1f), col(224, 188, 98));
      break;
    case Icon::Nmos:
    case Icon::Pmos: {  // TO-220: metalowa wypustka z otworem u góry, czarna obudowa, trzy nóżki
      for (const float x : {-0.4f, 0.f, 0.4f}) dl->AddLine(at(x, 0.3f), at(x, 0.95f), steel, w);
      dl->AddRectFilled(at(-0.6f, -0.9f), at(0.6f, -0.3f), steel, h * 0.06f);
      dl->AddCircleFilled(at(0.f, -0.6f), h * 0.14f, dark);
      dl->AddRectFilled(at(-0.6f, -0.3f), at(0.6f, 0.4f), col(40, 40, 44), h * 0.06f);
      const bool pIcon = icon == Icon::Pmos;
      dl->AddRectFilled(at(-0.4f, 0.f), at(0.4f, 0.1f), pIcon ? col(120, 160, 220) : col(200, 204, 210));
      break;
    }
    case Icon::Capacitor:
      dl->AddLine(at(-0.25f, 0.6f), at(-0.25f, 0.95f), steel, w);
      dl->AddLine(at(0.25f, 0.6f), at(0.25f, 0.95f), steel, w);
      dl->AddRectFilled(at(-0.5f, -0.85f), at(0.5f, 0.6f), col(40, 60, 110), h * 0.15f);
      dl->AddRectFilled(at(0.2f, -0.85f), at(0.4f, 0.6f), col(180, 186, 194));
      break;
    case Icon::Weight:
      dl->AddCircle(at(0.f, -0.6f), h * 0.22f, col(86, 92, 102), 0, w * 1.2f);
      dl->AddRectFilled(at(-0.7f, -0.45f), at(0.7f, 0.85f), col(120, 128, 138), h * 0.15f);
      break;
    case Icon::Lever:
      dl->AddRectFilled(at(-0.95f, -0.12f), at(0.95f, 0.12f), col(184, 136, 82), h * 0.06f);
      dl->AddTriangleFilled(at(0.f, 0.12f), at(-0.35f, 0.8f), at(0.35f, 0.8f), col(86, 92, 102));
      dl->AddCircleFilled(c, h * 0.16f, steel);
      break;
    case Icon::Spring: {
      dl->AddRectFilled(at(-0.7f, 0.65f), at(0.7f, 0.85f), col(86, 92, 102));
      dl->AddRectFilled(at(-0.65f, -0.85f), at(0.65f, -0.65f), steel);
      ImVec2 prev = at(0.f, 0.65f);
      for (int i = 1; i <= 6; ++i) {
        const ImVec2 next = at(i == 6 ? 0.f : (i % 2 == 0 ? -0.45f : 0.45f), 0.65f - 1.3f * i / 6.f);
        dl->AddLine(prev, next, steel, w);
        prev = next;
      }
      break;
    }
    case Icon::Piston:
      dl->AddLine(at(-0.5f, -0.9f), at(-0.5f, 0.9f), col(86, 92, 102), w * 1.2f);
      dl->AddLine(at(0.5f, -0.9f), at(0.5f, 0.9f), col(86, 92, 102), w * 1.2f);
      dl->AddRectFilled(at(-0.35f, -0.7f), at(0.35f, 0.1f), steel, h * 0.08f);
      break;
    case Icon::Relay:
      dl->AddRectFilled(at(-0.85f, -0.6f), at(0.85f, 0.55f), col(64, 74, 96), h * 0.12f);
      dl->AddRectFilled(at(-0.6f, -0.35f), at(-0.1f, 0.3f), col(184, 115, 51), h * 0.05f);
      dl->AddLine(at(0.05f, 0.25f), at(0.6f, -0.3f), steel, w);
      for (float x : {-0.6f, -0.3f, 0.f, 0.3f, 0.6f}) dl->AddLine(at(x, 0.55f), at(x, 0.85f), steel, w * 0.8f);
      break;
    case Icon::Inductor:  // miedziane zwoje na karkasie
      dl->AddLine(at(-0.95f, 0.f), at(0.95f, 0.f), steel, w);
      dl->AddRectFilled(at(-0.6f, -0.5f), at(0.6f, 0.5f), col(184, 115, 51), h * 0.08f);
      for (float x : {-0.4f, -0.15f, 0.1f, 0.35f}) dl->AddLine(at(x, -0.5f), at(x, 0.5f), col(130, 80, 36), w * 0.7f);
      break;
    case Icon::Transformer:  // rdzeń EI i dwa uzwojenia
      dl->AddRectFilled(at(-0.9f, -0.75f), at(0.9f, 0.75f), col(110, 116, 126), h * 0.06f);
      dl->AddRectFilled(at(-0.75f, -0.55f), at(-0.1f, 0.55f), col(184, 115, 51), h * 0.06f);
      dl->AddRectFilled(at(0.1f, -0.55f), at(0.75f, 0.55f), col(184, 115, 51), h * 0.06f);
      dl->AddRectFilled(at(-0.08f, -0.75f), at(0.08f, 0.75f), steel);
      break;
    case Icon::Fuse:  // szklana rurka z drucikiem i metalowymi końcówkami
      dl->AddRectFilled(at(-0.7f, -0.3f), at(0.7f, 0.3f), col(200, 220, 230), h * 0.1f);
      dl->AddLine(at(-0.7f, 0.f), at(0.7f, 0.f), col(120, 124, 130), w * 0.7f);
      dl->AddRectFilled(at(-0.95f, -0.32f), at(-0.65f, 0.32f), steel);
      dl->AddRectFilled(at(0.65f, -0.32f), at(0.95f, 0.32f), steel);
      break;
    case Icon::PushButton:  // czarna podstawa i czerwony grzybek
      dl->AddRectFilled(at(-0.8f, 0.f), at(0.8f, 0.6f), col(40, 40, 44), h * 0.06f);
      dl->AddRectFilled(at(-0.4f, -0.6f), at(0.4f, 0.f), col(200, 60, 50), h * 0.15f);
      for (float x : {-0.5f, 0.5f}) dl->AddLine(at(x, 0.6f), at(x, 0.95f), steel, w);
      break;
    case Icon::Bridge:  // czarna kostka z czterema nóżkami i znakami ~ + −
      for (float x : {-0.6f, -0.2f, 0.2f, 0.6f}) dl->AddLine(at(x, 0.4f), at(x, 0.95f), steel, w);
      dl->AddRectFilled(at(-0.85f, -0.6f), at(0.85f, 0.45f), col(40, 40, 44), h * 0.08f);
      dl->AddLine(at(-0.3f, -0.2f), at(0.3f, -0.2f), col(200, 204, 210), w * 0.7f);
      break;
    case Icon::DcSupply:  // czarna kostka zasilacza z dwiema szynami „=”
      dl->AddRectFilled(at(-0.85f, -0.7f), at(0.85f, 0.6f), col(34, 36, 40), h * 0.1f);
      dl->AddLine(at(-0.5f, -0.2f), at(0.5f, -0.2f), col(230, 200, 90), w * 0.9f);
      dl->AddLine(at(-0.5f, 0.2f), at(0.5f, 0.2f), col(230, 200, 90), w * 0.9f);
      break;
    case Icon::AcSource:  // obudowa zasilacza z sinusoidą
      dl->AddRectFilled(at(-0.85f, -0.7f), at(0.85f, 0.6f), col(64, 74, 96), h * 0.1f);
      for (int i = 0; i < 8; ++i) {
        const float x0 = -0.6f + 1.2f * i / 8.f, x1 = -0.6f + 1.2f * (i + 1) / 8.f;
        dl->AddLine(at(x0, -0.05f - 0.3f * std::sin(x0 * 5.2f)), at(x1, -0.05f - 0.3f * std::sin(x1 * 5.2f)),
                    col(230, 200, 90), w * 0.8f);
      }
      break;
  }
}

// Wiersz palety: miniatura i podpis; zachowuje się jak ImGui::Selectable (zaznaczenie, wyłączenie).
inline bool iconSelectable(const std::string& label, bool selected, Icon icon) {
  const float size = ImGui::GetTextLineHeight();
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::PushID(label.c_str());
  const bool clicked = ImGui::Selectable("##wiersz", selected, 0, {0.f, size});
  ImGui::PopID();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawIcon(dl, {pos.x + size * 0.5f, pos.y + size * 0.5f}, size * 0.5f, icon);
  dl->AddText({pos.x + size + ImGui::GetStyle().ItemInnerSpacing.x, pos.y}, ImGui::GetColorU32(ImGuiCol_Text),
              label.c_str());
  return clicked;
}

// Suwak przekroju przewodu po wartościach z kWireCrossSectionsMm2.
inline bool sectionSlider(const char* id, double& mm2) {
  constexpr int count = static_cast<int>(std::size(game::kWireCrossSectionsMm2));
  int index = 0;
  for (int i = 0; i < count; ++i) {
    if (game::kWireCrossSectionsMm2[i] == game::nearestWireSection(mm2)) index = i;
  }
  fieldLabel("Przekrój");
  if (!ImGui::SliderInt(id, &index, 0, count - 1, value(mm2, 2, "mm²").c_str(),
                        ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
    return false;
  }
  mm2 = game::kWireCrossSectionsMm2[index];
  return true;
}

inline double copperOhms(double lengthM, double mm2) {
  return sim::material(sim::MaterialId::Copper).resistivity * lengthM / (mm2 * 1e-6);
}

// Szerokość ścieżki PCB: suwak po kTraceWidthsMm, jak przekrój przewodu.
inline bool traceWidthSlider(const char* id, double& mm) {
  constexpr int count = static_cast<int>(std::size(game::kTraceWidthsMm));
  int index = 0;
  for (int i = 0; i < count; ++i) {
    if (std::abs(game::kTraceWidthsMm[i] - mm) < std::abs(game::kTraceWidthsMm[index] - mm)) index = i;
  }
  fieldLabel("Szerokość");
  if (!ImGui::SliderInt(id, &index, 0, count - 1, value(mm, 1, "mm").c_str(),
                        ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
    return false;
  }
  mm = game::kTraceWidthsMm[index];
  return true;
}

// Opór ścieżki miedzianej 35 µm o szerokości `mm` i długości `lengthM`.
inline double traceOhmsOf(double lengthM, double mm) { return copperOhms(lengthM, mm * game::kTraceThicknessM * 1e3); }

// Wielkości wynikające z parametrów, gracz widzi, co naprawdę zmienia suwak.
inline void derivedLines(const game::PartType& type, const game::PlacedPart& part) {
  if (type.kind == game::PartKind::Gear) line("Promień", value(game::gearRadius(type, part), 3, "m"));
  if (type.kind == game::PartKind::Battery) {
    const sim::BatteryParams bp = game::batteryParams(type, part);
    line("Opór wewn.", value(bp.internalOhms, 3, "Ω"));
    // zapas energii naładowanego źródła: U·C/2, bo napięcie maleje liniowo do zera
    line("Zapas (przy SEM)", value(bp.emf * bp.capacityAh * 3600.0 / 2.0, 0, "J"));
  }
}

// Suwaki parametrów jednej części; `onChange(klucz, wartość)` przy zmianie.
template <typename OnChange>
inline void paramSliders(const game::PartType& type, const game::Level& level, bool limitToLevel,
                  const std::map<std::string, double>& params, OnChange&& onChange) {
  for (const game::ParamDef& def : type.params) {
    const std::string key(def.key);
    const auto it = params.find(key);
    double v = it == params.end() ? def.defaultValue : it->second;
    const auto range = limitToLevel ? game::paramRange(type, def, level) : std::pair{def.min, def.max};
    fieldLabel(std::string(def.label).c_str());
    if (stepSlider(("##param_" + key).c_str(), def, range, v)) onChange(key, v);
  }
}

inline void drawDescription(std::string_view description) {
  ImGui::PushTextWrapPos(px(320.f));
  ImGui::TextUnformatted(std::string(description).c_str());
  ImGui::PopTextWrapPos();
}

// obudowa i układ nóżek jak w karcie katalogowej, jedna linia dla palety i postawionych części.
inline void pinoutLine(const std::string& pinout) {
  if (pinout.empty()) return;
  ImGui::PushTextWrapPos(px(320.f));
  ImGui::TextDisabled("Nóżki: %s", pinout.c_str());
  ImGui::PopTextWrapPos();
}

// `pinout` (poziomy z płytką): obudowa i układ nóżek jak w karcie katalogowej, pod opisem.
inline void descriptionTooltip(std::string_view title, std::string_view description, const std::string& pinout = {}) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted(std::string(title).c_str());
  ImGui::Separator();
  drawDescription(description);
  pinoutLine(pinout);
  ImGui::EndTooltip();
}

inline constexpr std::string_view kWireDescription =
    "Przewód łączy zaciski części. Wybierasz przekrój od 0,25 do 2,5 mm²: grubszy ma mniejszy opór, ale jest droższy. "
    "Zbyt duży prąd nagrzewa go i przepala izolację.";

inline constexpr std::string_view kTraceDescription =
    "Ścieżka miedziana na płytce biegnie poziomo i pionowo po otworach. Klikasz otwory po kolei; ścieżka kończy się na "
    "nóżce części, na końcu innej ścieżki albo po drugim kliknięciu w ten sam otwór. Miedź ma 35 µm grubości, a szerokość "
    "0,5, 1 albo 2 mm: węższa ma większy opór i przy dużym prądzie się przepala. Dwie ścieżki nie mogą się przeciąć — "
    "skrzyżowanie wymaga zworki.";

// Suwak grawitacji (piaskownica i pokazy).
inline void gravitySlider(double& gravity) {
  ImGui::TextDisabled("Świat");
  int hundredths = static_cast<int>(std::lround(gravity * 100.0));
  fieldLabel("Grawitacja");
  if (ImGui::SliderInt("##grawitacja", &hundredths, 0, 2000, value(hundredths / 100.0, 2, "m/s²").c_str(),
                       ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
    gravity = hundredths / 100.0;
  }
  ImGui::TextDisabled("Ziemia 9,81 · Mars 3,71 · Księżyc 1,62 m/s²");
}

}  // namespace ui::panel

// Paleta interfejsu: jedno źródło kolorów.

#pragma once

#include <imgui.h>

#include "core/EnergyStyle.h"

namespace ui {

// Paleta interfejsu, jedno źródło kolorów dla motywu, paneli i ekranów menu.
namespace palette {
inline constexpr ImVec4 kBrass{201 / 255.f, 162 / 255.f, 74 / 255.f, 1.f};        // akcent
inline constexpr ImVec4 kBrassHover{222 / 255.f, 184 / 255.f, 98 / 255.f, 1.f};
inline constexpr ImVec4 kBrassPressed{180 / 255.f, 142 / 255.f, 60 / 255.f, 1.f};
inline constexpr ImVec4 kBrassLight{226 / 255.f, 190 / 255.f, 110 / 255.f, 1.f};
inline constexpr ImVec4 kBrassText{0.89f, 0.75f, 0.45f, 1.f};                   // tekst akcentu na graficie
inline constexpr ImVec4 kText{230 / 255.f, 230 / 255.f, 226 / 255.f, 1.f};
inline constexpr ImVec4 kTextOnBrass{0.09f, 0.10f, 0.12f, 1.f};                 // kontrast ~6,8:1
inline constexpr ImVec4 kLine{58 / 255.f, 65 / 255.f, 75 / 255.f, 1.f};
inline constexpr ImVec4 kError{1.0f, 0.45f, 0.4f, 1.f};
// Serie wykresów (paleta odporna na daltonizm); w legendzie każda ma też nazwę.
inline constexpr ImVec4 kSeriesKinetic{86 / 255.f, 180 / 255.f, 233 / 255.f, 1.f};     // energia kinetyczna, prędkość
inline constexpr ImVec4 kSeriesPotential{80 / 255.f, 200 / 255.f, 150 / 255.f, 1.f};   // energia potencjalna
inline constexpr ImVec4 kSeriesSupplied{240 / 255.f, 228 / 255.f, 66 / 255.f, 1.f};    // energia ze źródeł, prąd
inline constexpr ImVec4 kSeriesDissipated{240 / 255.f, 120 / 255.f, 60 / 255.f, 1.f};  // energia rozproszona, siła
// Zapas energii źródła: te same liczby RGB i progi co pasek nad częścią (core/EnergyStyle.h).
constexpr ImVec4 fromRgb(const Rgb& c) { return {c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, 1.f}; }
inline constexpr ImVec4 kEnergyFull = fromRgb(kEnergyRgbOk);
inline constexpr ImVec4 kEnergyMid = fromRgb(kEnergyRgbMid);
inline constexpr ImVec4 kEnergyLow = fromRgb(kEnergyRgbLow);
inline constexpr ImVec4 energyColor(EnergyLevel l) {
  return l == EnergyLevel::Ok ? kEnergyFull : l == EnergyLevel::Mid ? kEnergyMid : kEnergyLow;
}
inline constexpr ImVec4 kModalBg{0.12f, 0.14f, 0.17f, 0.98f};                  // okno wyniku
}  // namespace palette

// Motyw interfejsu: grafitowe panele, akcent mosiężny jak koła zębate, zaokrąglenia i odstępy.
// Jedyne miejsce, gdzie ustawia się kolory i wymiary ImGui; skala interfejsu mnoży to, co tu ustawiono.
void applyTheme(ImGuiStyle&);

}  // namespace ui

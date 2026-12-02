// Progi i kolory zapasu energii wspólne dla renderu i interfejsu.

#pragma once

#include <array>
#include <cstdint>

// Zapas energii źródła: progi i kolory wspólne dla paska nad częścią (render) i podpowiedzi (ui).
// Render nie zna ImGui, ui nie zna renderera, oba budują swój kolor z tych samych liczb RGB.
enum class EnergyLevel { Ok, Mid, Low };

constexpr double kEnergyMidBelow = 0.3;  // poniżej tego ułamka energii: żółty
constexpr double kEnergyLowBelow = 0.1;  // poniżej: czerwony

constexpr EnergyLevel energyLevel(double fraction) {
  return fraction > kEnergyMidBelow ? EnergyLevel::Ok : fraction > kEnergyLowBelow ? EnergyLevel::Mid : EnergyLevel::Low;
}

using Rgb = std::array<uint8_t, 3>;
constexpr Rgb kEnergyRgbOk{80, 200, 150};
constexpr Rgb kEnergyRgbMid{240, 200, 66};
constexpr Rgb kEnergyRgbLow{255, 115, 102};
constexpr Rgb kEnergyRgbTrack{44, 48, 56};   // tło paska
constexpr Rgb kEnergyRgbOutline{8, 9, 11};   // cienki ciemny obrys dla kontrastu na każdym tle

constexpr Rgb energyRgb(EnergyLevel level) {
  return level == EnergyLevel::Ok ? kEnergyRgbOk : level == EnergyLevel::Mid ? kEnergyRgbMid : kEnergyRgbLow;
}

// Stałe fizyczne i przeliczniki jednostek (symulacja liczy w SI).

#pragma once

// Stałe fizyczne i przeliczniki. Symulacja liczy w SI.

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kGravity = 9.81;            // m/s²
inline constexpr double kMu0 = 1.25663706212e-6;    // H/m

// WZÓR: zamiana obrotów na prędkość kątową: ω = 2π * n / 60
constexpr double rpmToRadPerSec(double rpm) { return rpm * 2.0 * kPi / 60.0; }
constexpr double radPerSecToRpm(double radPerSec) { return radPerSec * 60.0 / (2.0 * kPi); }
constexpr double celsiusToKelvin(double c) { return c + 273.15; }
constexpr double kelvinToCelsius(double k) { return k - 273.15; }

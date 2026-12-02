// Wspólne stałe i pomocnicze funkcje plików App*.cpp (przestrzeń app::detail).

#pragma once

// Wspólne stałe i pomocnicze funkcje plików App*.cpp (tylko dla nich).

#include <filesystem>

#include <SDL3/SDL.h>

#include "render/Renderer2D.h"

namespace app::detail {

inline constexpr render::Color kBackground{30, 34, 40};
inline constexpr render::Color kGridMinor{255, 255, 255, 7};   // siatka przygaszona, tło, nie treść
inline constexpr render::Color kGridMajor{255, 255, 255, 18};
// nakładki obu edytorów
inline constexpr render::Color kGhostOk{120, 200, 255, 150};
inline constexpr render::Color kGhostBad{255, 90, 90, 150};
inline constexpr render::Color kDraft{255, 220, 120};
inline constexpr render::Color kSelection{255, 255, 255, 45};
inline constexpr render::Color kMesh{120, 230, 140};  // punkt styku zazębionych kół
inline constexpr int kMaxStepsPerFrame = 8;  // przy zadyszce zwalniamy zamiast nadrabiać w nieskończoność
inline const std::filesystem::path kAssets = MECHANIZM_ASSETS_DIR;

}  // namespace app::detail

// Walidacja poziomu i rozwiązania (geometria, limity, referencje).

#pragma once

#include <string>
#include <vector>

#include "game/Level.h"

namespace game {

// Punkt leży na terenie (także na krawędzi, z tolerancją 1 mm), tam wolno kotwić złącze.
inline constexpr float kOnTerrainTolerance = 1e-3f;
bool onTerrain(const Level&, Vec2 point);

// Sprawdza rozwiązanie względem poziomu. Zwraca komunikaty po polsku; pusty wektor = OK.
std::vector<std::string> validate(const Level&, const Solution&);

// Sprawdza sam poziom (przy wczytywaniu). Komunikaty po polsku; pusty wektor = OK.
std::vector<std::string> validateLevel(const Level&);
// Id poziomu jest nazwą pliku: tylko a-z, 0-9 i _, od 1 do 40 znaków.
bool isValidLevelId(std::string_view id);

}  // namespace game

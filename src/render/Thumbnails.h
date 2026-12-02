// LevelThumbnails: miniatury do kart wyboru poziomu.

#pragma once

#include <map>
#include <string>

#include "game/Level.h"
#include "render/Renderer2D.h"

namespace render {

// Miniatury poziomów do kart wyboru: poziom narysowany raz do tekstury OpenGL i trzymany w pamięci.
// Wymaga żywego kontekstu GL, clear() przed jego zniszczeniem.
class LevelThumbnails {
public:
  // Tekstura z podglądem (0 przy błędzie bufora ramki). Rysuje przy pierwszym użyciu danego id.
  // solution: części gracza na podglądzie (pokazy); nullptr, sam poziom.
  unsigned texture(const std::string& id, const game::Level&, Renderer2D&, int width, int height,
                   const game::Solution* solution = nullptr);
  void clear();

private:
  std::map<std::string, unsigned> textures_;
  unsigned framebuffer_ = 0;
};

}  // namespace render

// SceneRenderer i Effects: rysowanie poziomu i efektów.

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/Assembly.h"
#include "game/Level.h"
#include "render/Renderer2D.h"
#include "render/Visuals.h"

namespace render {

class Effects;

// Wszystko, czego potrzeba do narysowania poziomu. sim == nullptr w trybie budowy.
struct SceneView {
  const game::Level* level = nullptr;
  const game::Solution* solution = nullptr;
  const sim::Simulation* sim = nullptr;
  const game::SimBindings* bindings = nullptr;
  bool goalLit = false;  // ciało celu jest w strefie
  const Effects* effects = nullptr;
  bool showForces = false;  // strzałki sił w sworzniach i moment silnika (kolor naprężenia jest zawsze w biegu)
  // płytka od spodu, ścieżki i luty na wierzchu, części tylko obrysem. Z góry ścieżki prześwitują przez laminat.
  bool boardBottom = false;
};

void drawScene(Renderer2D&, const SceneView&);
// Pojedyncza część (np. „duch” przy stawianiu), bez symulacji, z podanym kolorem nadpisującym.
// `angle` obraca części osiowe (faza zębów ducha w zazębieniu).
// `board`: poziom z płytką, duch części w obudowie i prawdziwych wymiarach.
void drawPartGhost(Renderer2D&, const game::PlacedPart&, Color tint, float angle = 0.f,
                   const game::Level* board = nullptr);
// Tło: winieta pod całym widokiem kamery.
void drawBackdrop(Renderer2D&, const Camera2D&, Color);
// Tło ekranów menu: fasetowana siatka low-poly, która powoli faluje.
void drawMenuBackdrop(Renderer2D&, const Camera2D&, double timeS);

// Efekty zależne od stanu symulacji: iskry przy przepaleniu przewodu, dym ze spalonego albo gorącego
// silnika. Tylko obraz, symulacja o nich nie wie. update/reset w Visuals.cpp (bez OpenGL),
// draw w SceneRenderer.cpp.
class Effects {
public:
  void update(const SceneView&, double simDt);  // dt = czas symulacji od poprzedniej klatki
  void reset();
  void draw(Renderer2D&) const;
  // nazwy części spalonych od ostatniego wywołania, po jednej na spalenie (komunikaty w rogu).
  std::vector<std::string> takeBurnt();
  // Znaki „✕” nad spalonymi częściami: środek i połowa rozmiaru znaku (m).
  struct BurntMark {
    Vec2 at;
    float half = 0.f;
  };
  const std::vector<BurntMark>& burntMarks() const { return marks_; }

private:
  std::vector<std::string> burnt_;
  std::vector<BurntMark> marks_;
  std::map<int, bool> broken_;  // id przewodu albo części -> spalone w poprzedniej klatce
};

}  // namespace render

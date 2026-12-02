// Renderer2D: proste kształty 2D (prostokąt, koło, linia…) w jednolitym kolorze.

#pragma once

#include <cstdint>
#include <vector>

#include "core/Vec2.h"
#include "render/Camera2D.h"

namespace render {

struct Color {
  uint8_t r, g, b, a = 255;
};

// Prymitywy 2D rysowane jako instancje jednego czworokąta; kształt liczony w shaderze
// z funkcji odległości (SDF), krawędzie ostre na każdym zoomie. Współrzędne w metrach.
class Renderer2D {
public:
  bool init();
  void begin(const Camera2D&);
  void box(Vec2 center, Vec2 half, float angle, Color, float cornerRadius = 0.f);
  void circle(Vec2 center, float radius, Color, float angle = 0.f);
  void ring(Vec2 center, float radius, float thickness, Color);      // radius = promień zewnętrzny
  void line(Vec2 a, Vec2 b, float width, Color);                     // odcinek z zaokrąglonymi końcami
  // Koło zębate o zarysie trapezowym: promień podziałowy, liczba zębów; ząb 0 w kierunku `angle`.
  void gear(Vec2 center, float pitchRadius, int teeth, float angle, Color);
  // Płaski trójkąt (tło low-poly). Warstwa spodnia: trójkąty rysują się przed wszystkimi prymitywami.
  void triangle(Vec2 a, Vec2 b, Vec2 c, Color);

  // k 0-1: kolory mieszają się z `target` (przegrzanie, spalenie); 0, bez zmian
  void setTint(Color target, float k) {
    tint_ = target;
    tintAmount_ = k;
  }
  // obrazowe pogrubienie: kolejne kształty rosną k razy wokół własnych środków (1 = bez zmian)
  void setInflate(float k) { inflate_ = k; }
  float inflate() const { return inflate_; }
  void end();  // rysuje wszystko jednym wywołaniem

  float pixelsPerMeter() const { return camera_.pixelsPerMeter; }

private:
  struct Instance {
    float cx, cy, hx, hy, angle, kind, param, extra;
    Color color;
  };
  void push(Instance);
  struct TriVertex {
    float x, y;
    Color color;
  };
  std::vector<TriVertex> triangles_;
  unsigned triProgram_ = 0, triVao_ = 0, triVbo_ = 0;
  int uTriCamCenter_ = -1, uTriPpm_ = -1, uTriViewport_ = -1, uTriMirror_ = -1;

  std::vector<Instance> instances_;
  Camera2D camera_;
  float inflate_ = 1.f, tintAmount_ = 0.f;
  Color tint_{};
  unsigned program_ = 0, vao_ = 0, quadVbo_ = 0, instanceVbo_ = 0;
  int uCamCenter_ = -1, uPpm_ = -1, uViewport_ = -1, uMirror_ = -1;
};

}  // namespace render

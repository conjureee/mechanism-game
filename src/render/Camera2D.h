// Camera2D: widok świata 2D.

#pragma once

#include <optional>

#include "core/Vec2.h"

namespace render {

// prostokąt świata (płytka z marginesem), którego widok nie opuszcza.
struct CameraLimits {
  Vec2 min, max;
};

// Kamera 2D: świat w metrach (Y w górę) ↔ ekran w pikselach (Y w dół, początek w lewym górnym rogu).
class Camera2D {
public:
  Vec2 center{2.f, 1.25f};       // punkt świata w środku widoku
  float pixelsPerMeter = 300.f;
  Vec2 viewportPx{1600.f, 900.f};
  // lustro lewo-prawo wokół pionowej osi x = mirrorAxisX (płytka odwrócona spodem do góry). Punkt świata x
  // rysuje się tam, gdzie bez lustra leżałby 2·oś − x; center i zoom liczą się w tym odbitym układzie.
  bool mirrored = false;
  float mirrorAxisX = 0.f;
  Vec2 mirror(Vec2 world) const { return mirrored ? Vec2{2.f * mirrorAxisX - world.x, world.y} : world; }

  Vec2 worldToScreen(Vec2 world) const;
  Vec2 screenToWorld(Vec2 screen) const;
  void zoomAt(Vec2 screenPx, float factor);  // punkt pod kursorem zostaje w miejscu
  void panPixels(Vec2 deltaPx);
  // Z ograniczeniem: oddalenie najwyżej do chwili, gdy prostokąt wypełnia widok w jednym kierunku; przesunięcie tak,
  // żeby widok nie wyjeżdżał poza prostokąt (w kierunku, w którym widok jest szerszy, prostokąt cały w widoku).
  std::optional<CameraLimits> limits;
  // Pasy ekranu zajęte przez panele (px): ograniczenie liczy się dla widocznej części między nimi.
  float insetLeftPx = 0.f, insetRightPx = 0.f;
  void clampToLimits();
};

}  // namespace render

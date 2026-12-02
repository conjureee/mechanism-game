// Kamera 2D: przeliczanie świat ↔ ekran, zoom, ograniczenia.

#include "render/Camera2D.h"

#include <algorithm>

namespace render {

Vec2 Camera2D::worldToScreen(Vec2 worldPoint) const {
  const Vec2 world = mirror(worldPoint);
  return {(world.x - center.x) * pixelsPerMeter + viewportPx.x * 0.5f,
          viewportPx.y * 0.5f - (world.y - center.y) * pixelsPerMeter};
}

Vec2 Camera2D::screenToWorld(Vec2 screen) const {
  return mirror({center.x + (screen.x - viewportPx.x * 0.5f) / pixelsPerMeter,
                 center.y - (screen.y - viewportPx.y * 0.5f) / pixelsPerMeter});
}

void Camera2D::zoomAt(Vec2 screenPx, float factor) {
  const Vec2 anchor = mirror(screenToWorld(screenPx));  // w odbitym układzie, w którym leży center
  // płytka (limits): obudowy milimetrowe, więc przybliżenie dużo większe niż w scenach w skali metrów
  pixelsPerMeter = std::clamp(pixelsPerMeter * factor, 20.f, limits ? 200000.f : 5000.f);
  center += anchor - mirror(screenToWorld(screenPx));
  clampToLimits();
}

void Camera2D::panPixels(Vec2 deltaPx) {
  center -= Vec2{deltaPx.x / pixelsPerMeter, -deltaPx.y / pixelsPerMeter};
  clampToLimits();
}

void Camera2D::clampToLimits() {
  if (!limits) return;
  // center leży w odbitym układzie, prostokąt też odbijamy
  const Vec2 a = mirror(limits->min), b = mirror(limits->max);
  const Vec2 lo{std::min(a.x, b.x), std::min(a.y, b.y)}, hi{std::max(a.x, b.x), std::max(a.y, b.y)};
  const Vec2 size = hi - lo;
  const float usableW = viewportPx.x - insetLeftPx - insetRightPx;  // widok między panelami
  if (size.x <= 0.f || size.y <= 0.f || usableW <= 0.f || viewportPx.y <= 0.f) return;
  pixelsPerMeter = std::max(pixelsPerMeter, std::min(usableW / size.x, viewportPx.y / size.y));
  const auto axis = [](float c, float l, float h, float halfView) {
    // widok szerszy niż prostokąt: prostokąt cały w widoku (może leżeć z boku)
    return halfView * 2.f >= h - l ? std::clamp(c, h - halfView, l + halfView) : std::clamp(c, l + halfView, h - halfView);
  };
  // środek widocznej części w świecie = center + przesunięcie środka pasa między panelami względem środka ekranu
  const float offset = (insetLeftPx + 0.5f * usableW - 0.5f * viewportPx.x) / pixelsPerMeter;
  center.x = axis(center.x + offset, lo.x, hi.x, 0.5f * usableW / pixelsPerMeter) - offset;
  center.y = axis(center.y, lo.y, hi.y, 0.5f * viewportPx.y / pixelsPerMeter);
}

}  // namespace render

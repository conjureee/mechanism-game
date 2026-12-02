// Vec2: wektor 2D (metry w świecie, piksele na ekranie).

#pragma once

#include <cmath>

// Wektor 2D w metrach (świat) albo pikselach (ekran). Oś Y w górę w świecie.
struct Vec2 {
  float x = 0.f, y = 0.f;

  constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
  constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
  constexpr Vec2 operator-() const { return {-x, -y}; }
  constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
  constexpr Vec2 operator/(float s) const { return {x / s, y / s}; }
  constexpr Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
  constexpr Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
  constexpr bool operator==(const Vec2&) const = default;

  constexpr float dot(Vec2 o) const { return x * o.x + y * o.y; }
  float length() const { return std::sqrt(x * x + y * y); }
  // Obrót przeciwnie do ruchu wskazówek zegara o kąt w radianach.
  Vec2 rotated(float rad) const {
    const float c = std::cos(rad), s = std::sin(rad);
    return {x * c - y * s, x * s + y * c};
  }
};

constexpr Vec2 operator*(float s, Vec2 v) { return v * s; }

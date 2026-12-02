// Efekty wizualne: cząstki, iskry, kolory naprężeń.

#include "render/Visuals.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>

#include "core/Units.h"
#include "game/Board.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"
#include "render/SceneRenderer.h"

namespace render {

namespace {

constexpr float kSagPerMeter = 0.04f;   // zwis poziomego odcinka: 4% długości…
constexpr float kMaxSag = 0.03f;        // …ale najwyżej 3 cm
constexpr float kDotSpacing = 0.08f;    // m między kropkami prądu
constexpr double kDotSpeedPerA = 0.08;  // m/s na amper, widoczne, a nie oślepiające
constexpr double kDotMaxCurrent = 10.0;
constexpr double kDotMinCurrent = 1e-3;  // poniżej, „nie płynie”
constexpr double kHeatTintStartK = 353.15;  // 80 °C: korpus zaczyna czerwienieć…
constexpr double kHeatTintFullK = 473.15;   // …200 °C: granica rezystora

// xorshift32: ten sam strumień liczb dla tego samego ziarna (powtarzalne zrzuty)
struct Rng {
  uint32_t s;
  float next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s & 0xFFFFFF) / static_cast<float>(0x1000000);
  }
  float range(float lo, float hi) { return lo + (hi - lo) * next(); }
};

}  // namespace

std::vector<Vec2> sagPath(const std::vector<Vec2>& path, int steps) {
  if (path.size() < 2 || steps < 1) return path;
  std::vector<Vec2> out;
  out.reserve((path.size() - 1) * steps + 1);
  for (size_t i = 1; i < path.size(); ++i) {
    const Vec2 a = path[i - 1], b = path[i];
    const float length = (b - a).length();
    const float horizontal = length > 0.f ? std::abs(b.x - a.x) / length : 0.f;
    const float sag = std::min(kMaxSag, kSagPerMeter * length) * horizontal;
    for (int k = 0; k < steps; ++k) {
      const float t = static_cast<float>(k) / static_cast<float>(steps);
      out.push_back(a + (b - a) * t - Vec2{0.f, sag * 4.f * t * (1.f - t)});
    }
  }
  out.push_back(path.back());
  return out;
}

std::vector<Vec2> flowDots(const std::vector<Vec2>& path, double timeS, double currentA) {
  if (path.size() < 2 || std::abs(currentA) < kDotMinCurrent) return {};
  const double speed = kDotSpeedPerA * std::clamp(currentA, -kDotMaxCurrent, kDotMaxCurrent);
  double offset = std::fmod(timeS * speed, static_cast<double>(kDotSpacing));
  if (offset < 0.0) offset += kDotSpacing;
  std::vector<Vec2> dots;
  double start = 0.0;  // odległość od początku łamanej do początku odcinka
  double next = offset;
  for (size_t i = 1; i < path.size(); ++i) {
    const Vec2 a = path[i - 1], b = path[i];
    const double length = (b - a).length();
    while (next <= start + length) {
      const float t = length > 0.0 ? static_cast<float>((next - start) / length) : 0.f;
      dots.push_back(a + (b - a) * t);
      next += kDotSpacing;
    }
    start += length;
  }
  return dots;
}

std::map<int, float> gearPhases(const std::vector<const game::PlacedPart*>& parts) {
  std::map<int, const game::PlacedPart*> gears;
  for (const game::PlacedPart* p : parts) {
    const game::PartType* t = game::findPartType(p->type);
    if (t != nullptr && t->kind == game::PartKind::Gear) gears[p->id] = p;
  }
  std::multimap<int, int> edges;
  for (const game::GearMesh& m : game::findGearMeshes(parts)) {
    edges.emplace(m.a, m.b);
    edges.emplace(m.b, m.a);
  }
  const auto teeth = [&](int id) {
    const game::PlacedPart& p = *gears.at(id);
    return game::gearTeeth(*game::findPartType(p.type), p);
  };
  // przejście wszerz po grafie zazębień: pierwsze koło składowej ma fazę 0, każde następne
  // dostaje fazę z warunku „ząb w lukę”: uA + uB ≡ ½, gdzie u = (kierunek styku − faza)·z / 2π
  std::map<int, float> phases;
  for (const auto& [rootId, root] : gears) {
    if (phases.contains(rootId)) continue;
    phases[rootId] = 0.f;
    std::deque<int> queue{rootId};
    while (!queue.empty()) {
      const int a = queue.front();
      queue.pop_front();
      const auto [first, last] = edges.equal_range(a);
      for (auto it = first; it != last; ++it) {
        const int b = it->second;
        if (phases.contains(b)) continue;
        const Vec2 d = gears.at(b)->pos - gears.at(a)->pos;
        const double phi = std::atan2(d.y, d.x);
        const double za = teeth(a), zb = teeth(b);
        const double phase = phi + kPi - kPi / zb + (phi - phases.at(a)) * za / zb;
        phases[b] = static_cast<float>(std::remainder(phase, 2.0 * kPi / zb));
        queue.push_back(b);
      }
    }
  }
  return phases;
}

std::vector<Facet> lowPolyField(Vec2 min, Vec2 max, float cell, uint32_t seed, double timeS) {
  const int nx = std::max(1, static_cast<int>(std::lround((max.x - min.x) / cell)));
  const int ny = std::max(1, static_cast<int>(std::lround((max.y - min.y) / cell)));
  const float cx = (max.x - min.x) / static_cast<float>(nx), cy = (max.y - min.y) / static_cast<float>(ny);
  struct Node {
    Vec2 p;
    float h;
  };
  std::vector<Node> nodes(static_cast<size_t>((nx + 1) * (ny + 1)));
  Rng rng{seed * 2654435761u + 11u};
  for (int j = 0; j <= ny; ++j) {
    for (int i = 0; i <= nx; ++i) {
      // węzły brzegowe zostają na brzegu (pokrycie bez dziur); przesunięcie < ½ komórki, bez przewrotek
      const float jx = rng.range(-0.35f, 0.35f) * cx, jy = rng.range(-0.35f, 0.35f) * cy;
      const float phase = rng.range(0.f, 6.2831853f), amplitude = rng.range(0.3f, 1.f);
      const Vec2 p = min + Vec2{i * cx + (i > 0 && i < nx ? jx : 0.f), j * cy + (j > 0 && j < ny ? jy : 0.f)};
      const float h = amplitude * static_cast<float>(std::sin(timeS * 0.35 + phase)) * 0.6f * std::min(cx, cy);
      nodes[static_cast<size_t>(j * (nx + 1) + i)] = {p, h};
    }
  }
  const auto node = [&](int i, int j) { return nodes[static_cast<size_t>(j * (nx + 1) + i)]; };
  const float lx = -0.4f, ly = 0.6f, lz = 0.7f;
  const float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
  const auto facet = [&](Node a, Node b, Node c) {
    const float ux = b.p.x - a.p.x, uy = b.p.y - a.p.y, uz = b.h - a.h;
    const float vx = c.p.x - a.p.x, vy = c.p.y - a.p.y, vz = c.h - a.h;
    float nx3 = uy * vz - uz * vy, ny3 = uz * vx - ux * vz, nz3 = ux * vy - uy * vx;
    if (nz3 < 0.f) nx3 = -nx3, ny3 = -ny3, nz3 = -nz3;  // normalna zawsze „do widza”
    const float len = std::sqrt(nx3 * nx3 + ny3 * ny3 + nz3 * nz3);
    const float d = len > 0.f ? (nx3 * lx + ny3 * ly + nz3 * lz) / (len * ll) : 0.f;
    return Facet{a.p, b.p, c.p, std::clamp((d - lz / ll) * 5.f, -1.f, 1.f)};
  };
  std::vector<Facet> out;
  out.reserve(static_cast<size_t>(nx * ny * 2));
  for (int j = 0; j < ny; ++j) {
    for (int i = 0; i < nx; ++i) {
      const Node n00 = node(i, j), n10 = node(i + 1, j), n01 = node(i, j + 1), n11 = node(i + 1, j + 1);
      if ((i + j) % 2 == 0) {  // przekątne na przemian, mniej regularny wzór
        out.push_back(facet(n00, n10, n11));
        out.push_back(facet(n00, n11, n01));
      } else {
        out.push_back(facet(n00, n10, n01));
        out.push_back(facet(n10, n11, n01));
      }
    }
  }
  return out;
}

// --- efekty: wyzwalanie (rysowanie w SceneRenderer.cpp) ---

bool drawsInflatedOffBoard(const game::PartType& t) {
  return t.category == game::PartCategory::Electric && !t.axleMounted && t.kind != game::PartKind::LimitSwitch &&
         t.kind != game::PartKind::WeldContact;
}

std::string burnToast(std::string_view partName) { return "Spaliła się: " + std::string(partName); }

std::vector<std::string> Effects::takeBurnt() {
  std::vector<std::string> out;
  out.swap(burnt_);
  return out;
}

void Effects::reset() {
  burnt_.clear();
  marks_.clear();
  broken_.clear();
}

void Effects::update(const SceneView& v, double simDt) {
  if (v.sim == nullptr) {
    reset();
    return;
  }
  if (simDt <= 0.0) return;  // pauza

  std::vector<const game::PlacedPart*> parts;
  for (const game::PlacedPart& p : v.level->fixedParts) parts.push_back(&p);
  if (v.solution != nullptr) {
    for (const game::PlacedPart& p : v.solution->parts) parts.push_back(&p);
  }
  // każda spalona część dostaje znak „✕”
  marks_.clear();
  for (const game::PlacedPart* p : parts) {
    const game::PartType* t = game::findPartType(p->type);
    const auto it = v.bindings->components.find(p->id);
    if (t == nullptr || it == v.bindings->components.end()) continue;
    const sim::Readout ro = v.sim->readout(it->second);
    bool& was = broken_[p->id * 2];
    const Vec2 at = game::partPose(*v.sim, *v.bindings, *p).pos;  // znak jedzie z częścią
    if (ro.broken && !was) burnt_.emplace_back(t->displayName);
    was = ro.broken;
    if (ro.broken) {
      const game::BodyBox box = game::partBox(*v.level, *p);
      const float half = std::clamp(std::max(box.half.x, box.half.y), 0.004f, 0.05f) * (v.level->board ? 1.f : kSpacePartScale);
      marks_.push_back({at, half});
    }
  }
}

game::Zone thumbnailFrame(const game::Level& level, const game::Solution* solution) {
  if (!level.board) return level.bounds;
  const game::Solution empty{level.id};
  bool any = false;
  Vec2 lo{}, hi{};
  for (const game::PlacedPart* p : game::allParts(level, solution != nullptr ? *solution : empty)) {
    if (game::findPartType(p->type) == nullptr) continue;
    const game::BodyBox box = game::partBox(level, *p);
    const Vec2 a = box.center - box.half, b = box.center + box.half;
    lo = any ? Vec2{std::min(lo.x, a.x), std::min(lo.y, a.y)} : a;
    hi = any ? Vec2{std::max(hi.x, b.x), std::max(hi.y, b.y)} : b;
    any = true;
  }
  if (!any) return level.bounds;
  const float margin = 3.f * game::holePitch(level);
  return {(lo + hi) * 0.5f, (hi - lo) * 0.5f + Vec2{margin, margin}};
}

float heatAmount(double temperatureK) {
  return std::clamp(static_cast<float>((temperatureK - kHeatTintStartK) / (kHeatTintFullK - kHeatTintStartK)), 0.f, 1.f);
}

Color stressColor(float forceOverLimit) {
  const float ratio = std::isfinite(forceOverLimit) ? std::clamp(forceOverLimit, 0.f, 1.f) : 1.f;
  const float t = std::sqrt(ratio);
  const bool low = t < kStressYellowAt;
  const Color from = low ? kStressNeutral : kStressYellow, to = low ? kStressYellow : kStressRed;
  const float k = low ? t / kStressYellowAt : (t - kStressYellowAt) / (1.f - kStressYellowAt);
  const auto m = [k](uint8_t a, uint8_t b) { return static_cast<uint8_t>(std::lround(a + (b - a) * k)); };
  return {m(from.r, to.r), m(from.g, to.g), m(from.b, to.b), 255};
}

float torqueArrowRadius(double newtonMeters) {
  return 0.05f + 0.02f * std::log10(1.f + static_cast<float>(std::abs(newtonMeters)) * 100.f);
}

Color stressTint(Color base, float forceOverLimit) {
  const float ratio = std::isfinite(forceOverLimit) ? std::clamp(forceOverLimit, 0.f, 1.f) : 1.f;
  const float w = std::min(1.f, 1.5f * std::sqrt(ratio));
  const Color target = stressColor(ratio);
  const auto m = [w](uint8_t a, uint8_t b) { return static_cast<uint8_t>(std::lround(a + (b - a) * w)); };
  return {m(base.r, target.r), m(base.g, target.g), m(base.b, target.b), base.a};
}

}  // namespace render

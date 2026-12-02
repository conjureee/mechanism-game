// Przyciąganie przy stawianiu części.

#include "game/Snap.h"

#include <cmath>

#include "game/Machine.h"
#include "game/PartCatalog.h"

namespace game {

namespace {

constexpr float kPi = 3.14159265f;

}  // namespace

Vec2 snapToGrid(Vec2 world) {
  const float g = kGridStep;
  return {std::round(world.x / g) * g, std::round(world.y / g) * g};
}

std::vector<const PlacedPart*> allParts(const Level& level, const Solution& solution) {
  std::vector<const PlacedPart*> parts;
  parts.reserve(level.fixedParts.size() + solution.parts.size());
  for (const PlacedPart& p : level.fixedParts) parts.push_back(&p);
  for (const PlacedPart& p : solution.parts) parts.push_back(&p);
  return parts;
}

std::vector<Joint> allJoints(const Level& level, const Solution& solution) {
  std::vector<Joint> joints = level.fixedJoints;
  joints.insert(joints.end(), solution.joints.begin(), solution.joints.end());
  return joints;
}

Snap snapPlacement(const PlacedPart& part, Vec2 cursor, const std::vector<const PlacedPart*>& others) {
  const Snap grid{snapToGrid(cursor)};
  const PartType* type = findPartType(part.type);
  if (type == nullptr || !type->axleMounted) return grid;

  // 1. współosiowo: najbliższa oś w promieniu kCoaxialSnapRadius
  const PlacedPart* axle = nullptr;
  float best = kCoaxialSnapRadius;
  for (const PlacedPart* o : others) {
    const PartType* t = findPartType(o->type);
    if (t == nullptr || !t->axleMounted || o->id == part.id) continue;
    const float d = (o->pos - cursor).length();
    if (d <= best) {
      best = d;
      axle = o;
    }
  }
  if (axle != nullptr) return {axle->pos, SnapKind::Coaxial, axle->id};

  // 2. zazębienie: koło, dla którego kursor leży najbliżej okręgu r₁ + r₂ wokół jego osi
  if (type->kind != PartKind::Gear) return grid;
  const float r = gearRadius(*type, part);
  Snap mesh = grid;
  float bestGap = kMeshSnapBand;
  for (const PlacedPart* o : others) {
    const PartType* t = findPartType(o->type);
    if (t == nullptr || t->kind != PartKind::Gear || o->id == part.id) continue;
    const Vec2 offset = cursor - o->pos;
    const float distance = offset.length();
    const float target = r + gearRadius(*t, *o);
    const float gap = std::abs(distance - target);
    if (distance < kSamePivot || gap >= bestGap) continue;
    bestGap = gap;
    const float step = kMeshSnapAngleDeg * kPi / 180.f;
    const float angle = std::round(std::atan2(offset.y, offset.x) / step) * step;
    mesh = {o->pos + Vec2{std::cos(angle), std::sin(angle)} * target, SnapKind::Mesh, o->id};
  }
  return mesh;
}

std::vector<GearMesh> findGearMeshes(const std::vector<const PlacedPart*>& parts, const std::vector<Joint>& joints) {
  const MachinePlan plan = planMachines(parts, joints);
  std::vector<std::pair<const PlacedPart*, const PartType*>> gears;
  for (const PlacedPart* p : parts) {
    const PartType* t = findPartType(p->type);
    if (t != nullptr && t->kind == PartKind::Gear && plan.axleOf.count(p->id) != 0) gears.emplace_back(p, t);
  }
  const auto carrier = [&](const PlacedPart* p) { return plan.axles[plan.axleOf.at(p->id)].carrierGroup; };
  std::vector<GearMesh> meshes;
  for (size_t i = 0; i < gears.size(); ++i) {
    for (size_t j = i + 1; j < gears.size(); ++j) {
      const auto [pa, ta] = gears[i];
      const auto [pb, tb] = gears[j];
      const Vec2 offset = pb->pos - pa->pos;
      const float distance = offset.length();
      const float ra = gearRadius(*ta, *pa);
      if (distance <= kSamePivot) continue;  // ta sama oś
      if (carrier(pa) != carrier(pb)) continue;  // różne nośniki: więź przekładni ich nie zepnie
      if (std::abs(distance - (ra + gearRadius(*tb, *pb))) <= kMeshTolerance) {
        meshes.push_back({pa->id, pb->id, pa->pos + offset * (ra / distance)});
      }
    }
  }
  return meshes;
}

}  // namespace game

// Montaż maszyn: grupowanie części w bryły, osie i sworznie.

#include "game/Machine.h"

#include <algorithm>
#include <numeric>
#include <set>

#include "game/PartCatalog.h"

namespace game {

namespace {

// Części, które bez bryły nie przyjmą sworznia: nie stoją na osi i nie mają własnego ciała (swobodnego, na prowadnicy).
bool needsBodyForPin(const PartType& t) {
  if (t.axleMounted) return false;
  switch (t.kind) {
    case PartKind::Ball:
    case PartKind::Weight:
    case PartKind::Spring:
    case PartKind::Piston: return false;
    default: return true;
  }
}

bool isAtPivot(const Joint& j, Vec2 pivot) { return (j.pos - pivot).length() <= kSamePivot; }

struct UnionFind {
  std::vector<int> parent;
  explicit UnionFind(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0); }
  int find(int i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
  }
  void unite(int a, int b) {
    a = find(a);
    b = find(b);
    if (a != b) parent[std::max(a, b)] = std::min(a, b);  // korzeń: wcześniejsza część
  }
};

}  // namespace

bool boltLeavesOnShaft(const PlacedPart& part, const Joint& bolt, const std::vector<const PlacedPart*>& boltParts) {
  const PartType* type = findPartType(part.type);
  if (bolt.kind != JointKind::Bolt || type == nullptr || !type->axleMounted || type->kind == PartKind::Motor) return false;
  return std::any_of(boltParts.begin(), boltParts.end(), [&](const PlacedPart* other) {
    const PartType* t = findPartType(other->type);
    return t != nullptr && t->kind == PartKind::Motor && isAtPivot(bolt, other->pos) &&
           (part.pos - other->pos).length() <= kSamePivot;
  });
}

MachinePlan planMachines(const std::vector<const PlacedPart*>& input, const std::vector<Joint>& joints) {
  std::vector<std::pair<const PlacedPart*, const PartType*>> parts;
  std::map<int, int> index;  // id części -> indeks w parts
  for (const PlacedPart* p : input) {
    const PartType* t = findPartType(p->type);
    if (t == nullptr || index.count(p->id) != 0) continue;
    index[p->id] = static_cast<int>(parts.size());
    parts.emplace_back(p, t);
  }

  // grupy: składowe grafu śrub
  UnionFind sets(parts.size());
  std::vector<bool> inMachine(parts.size(), false), anchoredRoot(parts.size(), false);
  for (size_t i = 0; i < parts.size(); ++i) inMachine[i] = parts[i].second->kind == PartKind::Beam;
  for (const Joint& j : joints) {
    std::vector<const PlacedPart*> jointParts;
    for (int id : j.parts) {
      if (const auto it = index.find(id); it != index.end()) jointParts.push_back(parts[it->second].first);
    }
    int first = -1;
    for (int id : j.parts) {
      const auto it = index.find(id);
      if (it == index.end()) continue;
      const int i = it->second;
      if (boltLeavesOnShaft(*parts[i].first, j, jointParts)) continue;  // koło na wale przykręconego silnika
      if (j.kind == JointKind::Bolt) {
        inMachine[i] = true;
        if (first < 0) first = i;
        sets.unite(first, i);
      } else if (needsBodyForPin(*parts[i].second)) {
        inMachine[i] = true;
      }
    }
    if (j.kind == JointKind::Bolt && j.anchored && first >= 0) anchoredRoot[first] = true;  // korzeń poprawi pętla niżej
  }
  // Część osiowa (bez silnika) na sworzniach, z których żaden nie przechodzi przez jej oś (np. dźwignia przypięta
  // końcem): nie ma zawiasu w pos, więc jest zwykłą bryłą obracającą się wokół sworznia.
  for (size_t i = 0; i < parts.size(); ++i) {
    const auto [p, t] = parts[i];
    if (!t->axleMounted || t->kind == PartKind::Motor || inMachine[i]) continue;
    bool pinned = false, pinnedAtPivot = false;
    for (const Joint& j : joints) {
      if (j.kind != JointKind::Pin || std::find(j.parts.begin(), j.parts.end(), p->id) == j.parts.end()) continue;
      pinned = true;
      pinnedAtPivot = pinnedAtPivot || isAtPivot(j, p->pos);
    }
    inMachine[i] = pinned && !pinnedAtPivot;
  }
  std::vector<bool> anchored(parts.size(), false);
  for (size_t i = 0; i < parts.size(); ++i) {
    if (anchoredRoot[i]) anchored[sets.find(static_cast<int>(i))] = true;
  }

  MachinePlan plan;
  std::map<int, int> groupOfRoot;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (!inMachine[i]) continue;
    const int root = sets.find(static_cast<int>(i));
    auto [it, added] = groupOfRoot.try_emplace(root, static_cast<int>(plan.groups.size()));
    if (added) plan.groups.push_back({{}, anchored[root]});
    plan.groups[it->second].parts.push_back(parts[i].first->id);
    plan.groupOf[parts[i].first->id] = it->second;
  }

  // osie: części osiowe w tym samym miejscu; przykręcona część osiowa jest kształtem bryły, silnik zostawia wał
  for (const auto& [p, t] : parts) {
    if (!t->axleMounted) continue;
    if (plan.groupOf.count(p->id) != 0 && t->kind != PartKind::Motor) continue;
    auto it = std::find_if(plan.axles.begin(), plan.axles.end(),
                           [&](const AxlePlan& a) { return (a.pivot - p->pos).length() <= kSamePivot; });
    if (it == plan.axles.end()) {
      plan.axles.push_back({p->pos, {p}});
    } else {
      it->parts.push_back(p);
    }
  }
  for (size_t a = 0; a < plan.axles.size(); ++a) {
    AxlePlan& axle = plan.axles[a];
    std::set<int> ids;
    for (const PlacedPart* p : axle.parts) {
      ids.insert(p->id);
      plan.axleOf[p->id] = static_cast<int>(a);
    }
    // 1. przykręcony silnik: wał na zawiasie do bryły z obudową
    for (const PlacedPart* p : axle.parts) {
      const auto g = plan.groupOf.find(p->id);
      if (g != plan.groupOf.end()) {
        axle.carrierGroup = g->second;
        break;
      }
    }
    if (axle.carrierGroup != kWorldCarrier) continue;
    // 2. sworzeń przez oś (w jej punkcie): zawias do pierwszej bryły w złączu, a bez bryły (zakotwiony) do świata.
    //    Sworzeń poza osią to zwykły sworzeń między ciałem osi a bryłą (Assembly).
    for (const Joint& j : joints) {
      if (j.kind != JointKind::Pin || !isAtPivot(j, axle.pivot)) continue;
      if (std::none_of(j.parts.begin(), j.parts.end(), [&](int id) { return ids.count(id) != 0; })) continue;
      for (int id : j.parts) {
        const auto g = plan.groupOf.find(id);
        if (g == plan.groupOf.end() || ids.count(id) != 0) continue;
        axle.carrierGroup = g->second;
        axle.carrierJoint = j.id;
        break;
      }
      if (axle.carrierJoint < 0 && j.anchored) axle.carrierJoint = j.id;
      if (axle.carrierJoint >= 0) break;
    }
  }
  return plan;
}

}  // namespace game

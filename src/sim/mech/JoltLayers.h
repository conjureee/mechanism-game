// Warstwy kolizji Jolt.

#pragma once

// Warstwy kolizji: osie kolidują z terenem i z ciałami swobodnymi, ale nie ze sobą
// (zazębione koła zachodzą na siebie). Warstwa obiektu = rodzaj + 3 × warstwa konstrukcji (0, 1, 2).
// Różne warstwy konstrukcji się nie zderzają, teren zderza się ze wszystkimi.
// Nagłówek wewnętrzny, tylko dla PhysicsWorld.cpp.

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace sim::layers {

// rodzaje
constexpr JPH::ObjectLayer kStatic = 0;   // bryły zakotwione
constexpr JPH::ObjectLayer kAxle = 1;     // koła, przekładnie, czerpaki na osiach
constexpr JPH::ObjectLayer kDynamic = 2;  // kulki i inne ciała swobodne
constexpr int kKindCount = 3;
constexpr int kLayerCount = 3;

// Teren to nieruchomy rodzaj w osobnym rzędzie: zakotwiona belka należy do swojej warstwy, a teren do każdej.
constexpr JPH::ObjectLayer kTerrain = kStatic + kKindCount * kLayerCount;
// Bryły zatrzymane pod płaszczyzną zatrzymania: nie zderzają się z niczym, więc nic ich nie budzi ani nie popycha.
constexpr JPH::ObjectLayer kFrozen = kTerrain + 1;

constexpr JPH::ObjectLayer objectLayer(JPH::ObjectLayer kind, int layer) {
  return static_cast<JPH::ObjectLayer>(kind + kKindCount * layer);
}
constexpr JPH::ObjectLayer kindOf(JPH::ObjectLayer layer) { return layer % kKindCount; }

constexpr JPH::BroadPhaseLayer kBpNonMoving(0);
constexpr JPH::BroadPhaseLayer kBpMoving(1);
constexpr JPH::uint kBpCount = 2;

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
  JPH::uint GetNumBroadPhaseLayers() const override { return kBpCount; }
  JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
    return kindOf(layer) == kStatic ? kBpNonMoving : kBpMoving;
  }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
    return layer == kBpNonMoving ? "NonMoving" : "Moving";
  }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
  bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer bp) const override {
    if (layer == kFrozen) return false;
    if (kindOf(layer) != kStatic) return true;
    return bp == kBpMoving;  // nieruchome szukają tylko ruchomych
  }
};

// Ciała ruchome: swobodne i osie (do czujników krańcówek).
class MovingLayers final : public JPH::ObjectLayerFilter {
public:
  bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer != kFrozen && kindOf(layer) != kStatic; }
};

// Czujnik zamontowany na bryle: warstwa nośnika i teren. Na zakotwionym nośniku tylko to, co się rusza.
class SensorLayers final : public JPH::ObjectLayerFilter {
public:
  explicit SensorLayers(JPH::ObjectLayer carrier)
      : row_(carrier / kKindCount), onlyMoving_(kindOf(carrier) == kStatic), frozen_(carrier == kFrozen) {}
  bool ShouldCollide(JPH::ObjectLayer layer) const override {
    if (frozen_ || layer == kFrozen) return false;  // zatrzymany czujnik nic nie widzi
    if (onlyMoving_ && kindOf(layer) == kStatic) return false;
    return layer == kTerrain || layer / kKindCount == row_;
  }

private:
  int row_;
  bool onlyMoving_;
  bool frozen_;
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
  bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
    if (a == kFrozen || b == kFrozen) return false;
    const JPH::ObjectLayer kindA = kindOf(a), kindB = kindOf(b);
    if (kindA == kStatic && kindB == kStatic) return false;
    if (a == kTerrain || b == kTerrain) return true;
    if (a / kKindCount != b / kKindCount) return false;  // różne warstwy konstrukcji
    if (kindA == kDynamic || kindB == kDynamic) return true;  // ciała swobodne zderzają się ze wszystkim
    return kindA != kindB;                                    // oś-nieruchome tak, oś-oś nie
  }
};

}  // namespace sim::layers

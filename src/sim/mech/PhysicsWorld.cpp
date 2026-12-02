// Świat fizyki na Jolt (Plane2D): bryły, osie, sworznie, sensory.

#include "sim/mech/PhysicsWorld.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "core/Units.h"
#include "sim/mech/JoltLayers.h"
#include "sim/mech/MeshConstraint.h"

namespace sim {

namespace {

void ensureJoltInitialized() {
  static std::once_flag once;
  std::call_once(once, [] {
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
  });
}

// Domyślny promień zaokrąglenia Jolt (5 cm) jest dla skali człowieka; części mają centymetry.
float convexRadiusFor(float smallestHalfExtent) {
  return std::min(0.002f, 0.5f * smallestHalfExtent);
}

// Domyślny limit Jolt (47 rad/s) jest za niski: silnik 3000 obr/min to 314 rad/s, toczona kulka
// r = 3 cm przy 1,5 m/s ma 50 rad/s. Limit zostaje tylko jako bezpiecznik.
constexpr float kMaxAngularVelocity = 2000.f;

constexpr float kSamePivot = 1e-3f;  // osie bliżej siebie nie mają linii środków, m

// Koło siedzi na zawiasie, a zawias na nośniku, więc reakcja zazębienia dochodzi do nośnika dopiero po kilku
// iteracjach. Największy błąd przełożenia na ramieniu: para kół 0,26 % przy 10 iteracjach i 0,001 % przy 30,
// pociąg trzech kół 0,20 % przy 20 i 0,02 % przy 30. Zapas maleje z długością pociągu.
constexpr JPH::uint kMeshVelocitySteps = 30;

JPH::RefConst<JPH::Shape> createShape(const JPH::ShapeSettings& settings) {
  JPH::ShapeSettings::ShapeResult result = settings.Create();
  if (result.HasError()) throw std::runtime_error(result.GetError().c_str());
  return result.Get();
}

JPH::BodyID toId(BodyRef r) { return JPH::BodyID(r.raw); }
BodyRef toRef(JPH::BodyID id) { return {id.GetIndexAndSequenceNumber()}; }
Vec2 toVec2(JPH::Vec3 v) { return {v.GetX(), v.GetY()}; }
float angleAroundZ(JPH::Quat q) { return 2.f * std::atan2(q.GetZ(), q.GetW()); }

// Pary brył, które się nie zderzają. Podgrupa to indeks bryły. Tablica Jolta ma stały rozmiar
// kwadratowy względem liczby brył, a par jest niewiele.
class CollisionPairFilter final : public JPH::GroupFilter {
public:
  void add(JPH::uint32 a, JPH::uint32 b) { pairs_.insert(std::minmax(a, b)); }
  bool contains(JPH::uint32 a, JPH::uint32 b) const { return pairs_.count(std::minmax(a, b)) != 0; }
  bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override {
    return pairs_.count(std::minmax(a.GetSubGroupID(), b.GetSubGroupID())) == 0;
  }

private:
  std::set<std::pair<JPH::uint32, JPH::uint32>> pairs_;
};

// Warstwa obiektu dla rodzaju części; nieznana warstwa to błąd danych, a nie ciche zderzanie ze wszystkim.
JPH::ObjectLayer objectLayerFor(JPH::ObjectLayer kind, int layer) {
  if (layer < 0 || layer >= layers::kLayerCount) throw std::invalid_argument("nieznana warstwa kolizji");
  return layers::objectLayer(kind, layer);
}

// Czujnik na bryle nie widzi jej samej ani brył, z którymi ona się nie zderza.
class SensorBodyFilter final : public JPH::BodyFilter {
public:
  SensorBodyFilter(JPH::BodyID carrier, const CollisionPairFilter& pairs) : carrier_(carrier), pairs_(pairs) {}
  bool ShouldCollide(const JPH::BodyID& id) const override {
    return id != carrier_ && !pairs_.contains(id.GetIndex(), carrier_.GetIndex());
  }

private:
  JPH::BodyID carrier_;
  const CollisionPairFilter& pairs_;
};

}  // namespace

struct PhysicsWorld::Impl {
  layers::BroadPhaseLayers broadPhaseLayers;
  layers::ObjectVsBroadPhase objectVsBroadPhase;
  layers::ObjectPairs objectPairs;
  JPH::TempAllocatorImpl tempAllocator{16 * 1024 * 1024};
  JPH::JobSystemSingleThreaded jobSystem{JPH::cMaxPhysicsJobs};  // deterministycznie
  JPH::PhysicsSystem system;

  struct Axle {
    JPH::BodyID id;
    JPH::Ref<JPH::Constraint> hinge;
    Vec2 pivot;  // w świecie, a przy nośniku w układzie nośnika
    float inertiaAboutPivot;
    JPH::BodyID carrier;
  };
  std::vector<Axle> axles;
  struct Mesh {
    int a, b;
    double ratio;  // ω_b = ratio·ω_a (względem nośnika)
    JPH::Ref<MeshConstraint> constraint;
  };
  std::vector<Mesh> meshes;
  std::vector<JPH::BodyID> movingBodies;  // osie i ciała swobodne, do bilansu energii
  struct Slider {
    JPH::BodyID id;
    JPH::Ref<JPH::Constraint> constraint;
    Vec2 start, axis;  // oś w świecie, a przy nośniku w układzie nośnika
    float stiffness;
    JPH::BodyID carrier;
  };
  std::vector<Slider> sliders;

  // Sworzeń pęka, gdy średnia siła z kPinSamples kroków (12,5 ms) przekroczy limit.
  static constexpr int kPinSamples = 3;
  struct Pin {
    JPH::BodyID body;  // bryła, z którą jedzie punkt sworznia
    Vec2 localPoint;
    JPH::Ref<JPH::Constraint> hinge;
    float limitN;
    float samples[kPinSamples] = {};
    Vec2 directions[kPinSamples];  // impuls więzi w układzie świata (do strzałek sił)
    int sampleCount = 0;
    bool broken = false;
  };
  std::vector<Pin> pins;
  int substeps = 1;
  double pinDamping = 0.0;   // N·m·s/rad
  double pinFrictionJ = 0.0;  // praca tarcia w sworzniach
  double gravity = kGravity;
  float killY = -std::numeric_limits<float>::infinity();  // poniżej: bryła zatrzymana
  std::map<std::uint32_t, double> frozenEnergy;           // id bryły -> energia z chwili zatrzymania
  struct Parked {
    JPH::RVec3 position;
    JPH::Quat rotation;
  };
  std::map<std::uint32_t, Parked> frozenPose;  // id bryły -> poza z chwili zatrzymania

  bool frozen(JPH::BodyID id) const { return frozenEnergy.contains(id.GetIndexAndSequenceNumber()); }

  JPH::Ref<CollisionPairFilter> collisionPairs = new CollisionPairFilter;

  JPH::BodyInterface& bodies() { return system.GetBodyInterfaceNoLock(); }
  const JPH::BodyInterface& bodies() const { return system.GetBodyInterfaceNoLock(); }

  Vec2 pointToWorld(JPH::BodyID id, Vec2 local) const {
    return toVec2(bodies().GetPosition(id)) + local.rotated(angleAroundZ(bodies().GetRotation(id)));
  }
  Vec2 pointToLocal(JPH::BodyID id, Vec2 world) const {
    return (world - toVec2(bodies().GetPosition(id))).rotated(-angleAroundZ(bodies().GetRotation(id)));
  }

  // Więź między bryłami; nieważny `first` oznacza świat.
  JPH::Ref<JPH::Constraint> createLink(const JPH::TwoBodyConstraintSettings& settings, JPH::BodyID first,
                                       JPH::BodyID second) {
    JPH::Ref<JPH::Constraint> constraint;
    if (first.IsInvalid()) {
      JPH::BodyLockWrite lock(system.GetBodyLockInterfaceNoLock(), second);
      constraint = settings.Create(JPH::Body::sFixedToWorld, lock.GetBody());
    } else {
      constraint = bodies().CreateConstraint(&settings, first, second);
    }
    system.AddConstraint(constraint);
    return constraint;
  }

  // WZÓR: energia kinetyczna ruchu postępowego i obrotowego: E_k = ½mv² + ½Iω²
  // ½mv² + ½Iω² jednej bryły ruchomej
  double bodyKinetic(JPH::BodyID id) const {
    JPH::BodyLockRead lock(system.GetBodyLockInterfaceNoLock(), id);
    const JPH::Body& body = lock.GetBody();
    const JPH::MotionProperties* mp = body.GetMotionProperties();
    const double mass = 1.0 / mp->GetInverseMass();
    const double invInertiaZ = body.GetInverseInertia()(2, 2);
    const double w = body.GetAngularVelocity().GetZ();
    double energy = 0.5 * mass * body.GetLinearVelocity().LengthSq();
    if (invInertiaZ > 0.0) energy += 0.5 * w * w / invInertiaZ;
    return energy;
  }

  // WZÓR: energia mechaniczna: E = E_k + m * g * h
  // ½mv² + ½Iω² + m·g·y jednej bryły ruchomej (środek masy)
  double bodyEnergy(JPH::BodyID id) const {
    JPH::BodyLockRead lock(system.GetBodyLockInterfaceNoLock(), id);
    const JPH::Body& body = lock.GetBody();
    const JPH::MotionProperties* mp = body.GetMotionProperties();
    const double mass = 1.0 / mp->GetInverseMass();
    const double invInertiaZ = body.GetInverseInertia()(2, 2);
    const double v2 = body.GetLinearVelocity().LengthSq();
    const double w = body.GetAngularVelocity().GetZ();
    double energy = 0.5 * mass * v2 + mass * gravity * body.GetCenterOfMassPosition().GetY();
    if (invInertiaZ > 0.0) energy += 0.5 * w * w / invInertiaZ;
    return energy;
  }

  // Zatrzymuje całą maszynę: bryłę i wszystkie ruchome bryły połączone z nią włączonymi więzami (sworznie, zazębienia,
  // zawiasy osi, prowadnice). Dezaktywacja jednej bryły z grupy zostawiłaby partnerów więzi w ruchu, ciągnęliby ją
  // z powrotem albo spadali dalej, więc zamrażamy całą grupę naraz. Pęknięty sworzeń (więź wyłączona) rozcina grupę.
  // Bryły nieruchome (teren, zakotwiczenie) nie łączą grup. Energia każdej bryły z chwili zatrzymania trafia do dziennika.
  void freezeGroup(JPH::BodyID start) {
    std::map<std::uint32_t, std::vector<std::uint32_t>> links;  // sąsiedzi po więzach
    for (const JPH::Ref<JPH::Constraint>& c : system.GetConstraints()) {
      if (c->GetType() != JPH::EConstraintType::TwoBodyConstraint || !c->GetEnabled()) continue;
      const auto* two = static_cast<const JPH::TwoBodyConstraint*>(c.GetPtr());
      const JPH::Body* b1 = two->GetBody1();
      const JPH::Body* b2 = two->GetBody2();
      if (b1->IsStatic() || b2->IsStatic()) continue;
      links[b1->GetID().GetIndexAndSequenceNumber()].push_back(b2->GetID().GetIndexAndSequenceNumber());
      links[b2->GetID().GetIndexAndSequenceNumber()].push_back(b1->GetID().GetIndexAndSequenceNumber());
    }
    std::vector<std::uint32_t> queue{start.GetIndexAndSequenceNumber()};
    std::set<std::uint32_t> seen{queue.front()};
    for (size_t q = 0; q < queue.size(); ++q) {
      const JPH::BodyID id(queue[q]);
      if (!frozenEnergy.contains(queue[q])) {
        frozenEnergy[queue[q]] = bodyEnergy(id);  // przed wyzerowaniem prędkości
        frozenPose[queue[q]] = {bodies().GetPosition(id), bodies().GetRotation(id)};
        bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bodies().DeactivateBody(id);
        bodies().SetObjectLayer(id, layers::kFrozen);  // bez zderzeń: nic jej nie obudzi ani nie popchnie
      }
      for (std::uint32_t next : links[queue[q]]) {
        if (seen.insert(next).second) queue.push_back(next);
      }
    }
  }

  void disableCollision(JPH::BodyID a, JPH::BodyID b) {
    if (a.IsInvalid() || b.IsInvalid() || a == b) return;
    collisionPairs->add(a.GetIndex(), b.GetIndex());
    bodies().SetCollisionGroup(a, JPH::CollisionGroup(collisionPairs, 0, a.GetIndex()));
    bodies().SetCollisionGroup(b, JPH::CollisionGroup(collisionPairs, 0, b.GetIndex()));
  }

  // Czy obrócony prostokąt nachodzi na jakieś ciało przepuszczone przez filtry.
  bool overlapsBox(Vec2 center, Vec2 halfExtents, float angleRad, const JPH::BroadPhaseLayerFilter& broadPhase,
                   const JPH::ObjectLayerFilter& objectLayers, const JPH::BodyFilter& bodyFilter) const {
    const float smallest = std::min({halfExtents.x, halfExtents.y, kDepth / 2});
    const JPH::RefConst<JPH::Shape> box =
        new JPH::BoxShape(JPH::Vec3(halfExtents.x, halfExtents.y, kDepth / 2), convexRadiusFor(smallest));
    const JPH::RMat44 transform = JPH::RMat44::sRotationTranslation(JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), angleRad),
                                                                    JPH::RVec3(center.x, center.y, 0.f));
    JPH::CollideShapeSettings settings;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> collector;
    system.GetNarrowPhaseQuery().CollideShape(box, JPH::Vec3::sOne(), transform, settings, JPH::RVec3::sZero(), collector,
                                              broadPhase, objectLayers, bodyFilter);
    return collector.HadHit();
  }

  float sliderOffset(const Slider& s) const {
    if (s.carrier.IsInvalid()) return (toVec2(bodies().GetPosition(s.id)) - s.start).dot(s.axis);
    return static_cast<const JPH::SliderConstraint*>(s.constraint.GetPtr())->GetCurrentPosition();
  }

  float pinAverage(const Pin& p) const {
    if (p.broken || p.sampleCount == 0) return 0.f;
    const int n = std::min(p.sampleCount, kPinSamples);
    float sum = 0.f;
    for (int i = 0; i < n; ++i) sum += p.samples[i];
    return sum / static_cast<float>(n);
  }

  Vec2 pinDirection(const Pin& p) const {
    if (p.broken || p.sampleCount == 0) return {};
    Vec2 sum;
    for (int i = 0; i < std::min(p.sampleCount, kPinSamples); ++i) sum = sum + p.directions[i];
    const float len = sum.length();
    return len > 1e-9f ? sum * (1.f / len) : Vec2{};
  }

  // Jolt trzyma impuls tylko z ostatniego podkroku, więc siła to impuls przez dt podkroku.
  void updatePins(float substepDt) {
    for (Pin& p : pins) {
      if (p.broken) continue;
      const auto* hinge = static_cast<const JPH::HingeConstraint*>(p.hinge.GetPtr());
      const JPH::Vec3 lambda = hinge->GetTotalLambdaPosition();
      p.samples[p.sampleCount % kPinSamples] = lambda.Length() / substepDt;
      p.directions[p.sampleCount % kPinSamples] = {lambda.GetX() / substepDt, lambda.GetY() / substepDt};
      ++p.sampleCount;
      if (p.limitN > 0.f && p.sampleCount >= kPinSamples && pinAverage(p) > p.limitN) {
        p.hinge->SetEnabled(false);
        p.broken = true;
      }
    }
  }
};

PhysicsWorld::PhysicsWorld() {
  ensureJoltInitialized();
  impl_ = std::make_unique<Impl>();
  impl_->system.Init(4096, 0, 8192, 8192, impl_->broadPhaseLayers, impl_->objectVsBroadPhase,
                     impl_->objectPairs);
  JPH::PhysicsSettings settings = impl_->system.GetPhysicsSettings();
  settings.mPenetrationSlop = 0.001f;
  settings.mSpeculativeContactDistance = 0.005f;
  settings.mAllowSleeping = false;
  impl_->system.SetPhysicsSettings(settings);
  impl_->system.SetGravity(JPH::Vec3(0.f, static_cast<float>(-kGravity), 0.f));
}

PhysicsWorld::~PhysicsWorld() = default;

BodyRef PhysicsWorld::addStaticBox(Vec2 center, Vec2 halfExtents, float angleRad, MaterialId mat) {
  const float smallest = std::min({halfExtents.x, halfExtents.y, kDepth / 2});
  JPH::BoxShapeSettings shape(JPH::Vec3(halfExtents.x, halfExtents.y, kDepth / 2),
                              convexRadiusFor(smallest));
  JPH::BodyCreationSettings bcs(createShape(shape), JPH::RVec3(center.x, center.y, 0.f),
                                JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), angleRad),
                                JPH::EMotionType::Static, layers::kTerrain);
  bcs.mFriction = material(mat).friction;
  bcs.mRestitution = material(mat).restitution;
  return toRef(impl_->bodies().CreateAndAddBody(bcs, JPH::EActivation::DontActivate));
}

BodyRef PhysicsWorld::addBall(Vec2 center, float radius, MaterialId mat, int layer) {
  JPH::SphereShapeSettings shape(radius);
  shape.SetDensity(material(mat).density);
  JPH::BodyCreationSettings bcs(createShape(shape), JPH::RVec3(center.x, center.y, 0.f),
                                JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic,
                                objectLayerFor(layers::kDynamic, layer));
  bcs.mAllowedDOFs = JPH::EAllowedDOFs::Plane2D;
  bcs.mMotionQuality = JPH::EMotionQuality::LinearCast;
  bcs.mMaxAngularVelocity = kMaxAngularVelocity;
  bcs.mLinearDamping = 0.f;
  bcs.mAngularDamping = 0.f;
  bcs.mAllowSleeping = false;
  bcs.mFriction = material(mat).friction;
  bcs.mRestitution = material(mat).restitution;
  const JPH::BodyID id = impl_->bodies().CreateAndAddBody(bcs, JPH::EActivation::Activate);
  impl_->movingBodies.push_back(id);
  return toRef(id);
}

namespace {

void setFreeBodyDefaults(JPH::BodyCreationSettings& bcs, MaterialId mat) {
  bcs.mAllowedDOFs = JPH::EAllowedDOFs::Plane2D;
  bcs.mMotionQuality = JPH::EMotionQuality::LinearCast;
  bcs.mMaxAngularVelocity = kMaxAngularVelocity;
  bcs.mLinearDamping = 0.f;
  bcs.mAngularDamping = 0.f;
  bcs.mAllowSleeping = false;
  bcs.mFriction = material(mat).friction;
  bcs.mRestitution = material(mat).restitution;
}

JPH::BodyCreationSettings freeBoxSettings(Vec2 center, Vec2 half, float angleRad, MaterialId mat, int layer) {
  const float smallest = std::min({half.x, half.y, kDepth / 2});
  JPH::BoxShapeSettings shape(JPH::Vec3(half.x, half.y, kDepth / 2), convexRadiusFor(smallest));
  shape.SetDensity(material(mat).density);
  JPH::BodyCreationSettings bcs(createShape(shape), JPH::RVec3(center.x, center.y, 0.f),
                                JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), angleRad), JPH::EMotionType::Dynamic,
                                objectLayerFor(layers::kDynamic, layer));
  setFreeBodyDefaults(bcs, mat);
  return bcs;
}

// Gęstość dająca zadaną masę części przy grubości kDepth.
float shapeDensity(const BodyShape& s, bool isStatic) {
  if (s.mass <= 0.f) {
    if (!isStatic) throw std::invalid_argument("część ruchomej bryły bez masy");
    return material(s.material).density;
  }
  const float area = s.radius > 0.f ? JPH::JPH_PI * s.radius * s.radius : 4.f * s.half.x * s.half.y;
  return s.mass / (area * kDepth);
}

}  // namespace

BodyRef PhysicsWorld::addBox(Vec2 center, Vec2 halfExtents, float angleRad, MaterialId mat, int layer) {
  const JPH::BodyID id = impl_->bodies().CreateAndAddBody(freeBoxSettings(center, halfExtents, angleRad, mat, layer),
                                                          JPH::EActivation::Activate);
  impl_->movingBodies.push_back(id);
  return toRef(id);
}

SliderRef PhysicsWorld::addSlider(const SliderDesc& d) {
  const JPH::BodyID id =
      impl_->bodies().CreateAndAddBody(freeBoxSettings(d.start, d.halfExtents, d.angle, d.material, d.layer), JPH::EActivation::Activate);
  impl_->movingBodies.push_back(id);
  const JPH::BodyID carrier = toId(d.carrier);
  impl_->disableCollision(carrier, id);
  JPH::SliderConstraintSettings s;
  s.mSpace = JPH::EConstraintSpace::WorldSpace;
  s.mAutoDetectPoint = true;
  s.mSliderAxis1 = s.mSliderAxis2 = JPH::Vec3(d.axis.x, d.axis.y, 0.f).Normalized();
  s.mNormalAxis1 = s.mNormalAxis2 = JPH::Vec3::sAxisZ();
  s.mLimitsMin = std::min(d.minOffset, 0.f);
  s.mLimitsMax = std::max(d.maxOffset, 0.f);
  if (d.stiffness > 0.f) {
    // silnik w trybie położenia z miękkością „sztywność + tłumienie” to sprężyna F = −k·x − c·v
    s.mMotorSettings = JPH::MotorSettings(JPH::ESpringMode::StiffnessAndDamping, d.stiffness, d.damping);
  }
  const JPH::Ref<JPH::Constraint> constraint = impl_->createLink(s, carrier, id);
  if (d.stiffness > 0.f) {
    auto* slider = static_cast<JPH::SliderConstraint*>(constraint.GetPtr());
    slider->SetMotorState(JPH::EMotorState::Position);
    slider->SetTargetPosition(0.f);
  }
  const float length = d.axis.length();
  Vec2 axis = d.axis * (length > 0.f ? 1.f / length : 0.f);
  if (!carrier.IsInvalid()) axis = axis.rotated(-angleAroundZ(impl_->bodies().GetRotation(carrier)));
  impl_->sliders.push_back({id, constraint, d.start, axis, d.stiffness, carrier});
  return {static_cast<int>(impl_->sliders.size() - 1)};
}

float PhysicsWorld::sliderOffset(SliderRef s) const { return impl_->sliderOffset(impl_->sliders[s.index]); }

BodyRef PhysicsWorld::sliderBody(SliderRef s) const { return toRef(impl_->sliders[s.index].id); }

void PhysicsWorld::applyTorque(BodyRef b, float torqueNm) {
  if (toId(b).IsInvalid() || impl_->frozen(toId(b))) return;
  impl_->bodies().AddTorque(toId(b), JPH::Vec3(0.f, 0.f, torqueNm));
}

BodyRef PhysicsWorld::addMachineBody(const MachineBodyDesc& desc) {
  if (desc.shapes.empty()) throw std::invalid_argument("bryła bez kształtów");

  JPH::StaticCompoundShapeSettings compound;
  const JPH::Quat discRotation = JPH::Quat::sRotation(JPH::Vec3::sAxisX(), 0.5f * JPH::JPH_PI);
  for (const BodyShape& s : desc.shapes) {
    const JPH::Vec3 position(s.offset.x, s.offset.y, 0.f);
    const float density = shapeDensity(s, desc.isStatic);
    if (s.radius > 0.f) {
      auto* cyl = new JPH::CylinderShapeSettings(kDepth / 2, s.radius, convexRadiusFor(std::min(s.radius, kDepth / 2)));
      cyl->SetDensity(density);
      compound.AddShape(position, discRotation, cyl);
    } else {
      const float smallest = std::min({s.half.x, s.half.y, kDepth / 2});
      auto* box = new JPH::BoxShapeSettings(JPH::Vec3(s.half.x, s.half.y, kDepth / 2), convexRadiusFor(smallest));
      box->SetDensity(density);
      compound.AddShape(position, JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), s.angle), box);
    }
  }

  const MaterialId surface = desc.shapes.front().material;
  JPH::BodyCreationSettings bcs(createShape(compound), JPH::RVec3(desc.origin.x, desc.origin.y, 0.f),
                                JPH::Quat::sIdentity(),
                                desc.isStatic ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic,
                                objectLayerFor(desc.isStatic ? layers::kStatic : layers::kDynamic, desc.layer));
  if (desc.isStatic) {
    bcs.mFriction = material(surface).friction;
    bcs.mRestitution = material(surface).restitution;
    return toRef(impl_->bodies().CreateAndAddBody(bcs, JPH::EActivation::DontActivate));
  }
  setFreeBodyDefaults(bcs, surface);
  const JPH::BodyID id = impl_->bodies().CreateAndAddBody(bcs, JPH::EActivation::Activate);
  impl_->movingBodies.push_back(id);
  return toRef(id);
}

PinRef PhysicsWorld::addPin(BodyRef a, BodyRef b, Vec2 point, float breakForceN) {
  JPH::BodyID first = toId(a), second = toId(b);
  if (second.IsInvalid()) std::swap(first, second);  // świat zawsze jako pierwszy
  if (second.IsInvalid() || first == second) throw std::invalid_argument("sworzeń wymaga dwóch różnych brył");

  JPH::HingeConstraintSettings hinge;
  hinge.mSpace = JPH::EConstraintSpace::WorldSpace;
  hinge.mPoint1 = hinge.mPoint2 = JPH::RVec3(point.x, point.y, 0.f);
  hinge.mHingeAxis1 = hinge.mHingeAxis2 = JPH::Vec3::sAxisZ();
  hinge.mNormalAxis1 = hinge.mNormalAxis2 = JPH::Vec3::sAxisX();
  impl_->disableCollision(first, second);

  Impl::Pin pin;
  pin.body = first.IsInvalid() ? second : first;
  pin.localPoint = impl_->pointToLocal(pin.body, point);
  pin.hinge = impl_->createLink(hinge, first, second);
  pin.limitN = breakForceN;
  impl_->pins.push_back(pin);
  return {static_cast<int>(impl_->pins.size() - 1)};
}

float PhysicsWorld::pinForce(PinRef p) const { return impl_->pinAverage(impl_->pins[p.index]); }
Vec2 PhysicsWorld::pinForceDirection(PinRef p) const { return impl_->pinDirection(impl_->pins[p.index]); }
float PhysicsWorld::pinLimit(PinRef p) const { return impl_->pins[p.index].limitN; }
bool PhysicsWorld::pinBroken(PinRef p) const { return impl_->pins[p.index].broken; }
Vec2 PhysicsWorld::pinPoint(PinRef p) const {
  const Impl::Pin& pin = impl_->pins[p.index];
  return impl_->pointToWorld(pin.body, pin.localPoint);
}

void PhysicsWorld::disableCollision(BodyRef a, BodyRef b) { impl_->disableCollision(toId(a), toId(b)); }

AxleRef PhysicsWorld::addAxle(const AxleDesc& desc) {
  if (desc.discs.empty() && desc.boxes.empty()) throw std::invalid_argument("oś bez kształtów");

  JPH::StaticCompoundShapeSettings compound;
  const JPH::Quat discRotation = JPH::Quat::sRotation(JPH::Vec3::sAxisX(), 0.5f * JPH::JPH_PI);
  for (const AxleDisc& d : desc.discs) {
    auto* cyl = new JPH::CylinderShapeSettings(kDepth / 2, d.radius,
                                               convexRadiusFor(std::min(d.radius, kDepth / 2)));
    cyl->SetDensity(material(d.material).density);
    compound.AddShape(JPH::Vec3(d.offset.x, d.offset.y, 0.f), discRotation, cyl);
  }
  for (const AxleBox& b : desc.boxes) {
    const float smallest = std::min({b.halfExtents.x, b.halfExtents.y, kDepth / 2});
    auto* box = new JPH::BoxShapeSettings(JPH::Vec3(b.halfExtents.x, b.halfExtents.y, kDepth / 2),
                                          convexRadiusFor(smallest));
    box->SetDensity(material(b.material).density);
    compound.AddShape(JPH::Vec3(b.offset.x, b.offset.y, 0.f),
                      JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), b.angle), box);
  }
  const JPH::RefConst<JPH::Shape> shape = createShape(compound);

  const MaterialId surface = desc.discs.empty() ? desc.boxes.front().material
                                                : desc.discs.front().material;
  JPH::BodyCreationSettings bcs(shape, JPH::RVec3(desc.pivot.x, desc.pivot.y, 0.f),
                                JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, objectLayerFor(layers::kAxle, desc.layer));
  bcs.mAllowedDOFs = JPH::EAllowedDOFs::Plane2D;
  bcs.mMaxAngularVelocity = kMaxAngularVelocity;
  bcs.mLinearDamping = 0.f;
  bcs.mAngularDamping = 0.f;
  bcs.mAllowSleeping = false;
  bcs.mFriction = material(surface).friction;
  bcs.mRestitution = material(surface).restitution;
  JPH::MassProperties mass = shape->GetMassProperties();
  mass.mInertia(2, 2) += desc.extraInertia;
  bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
  bcs.mMassPropertiesOverride = mass;

  const JPH::BodyID id = impl_->bodies().CreateAndAddBody(bcs, JPH::EActivation::Activate);
  impl_->movingBodies.push_back(id);
  const JPH::BodyID carrier = toId(desc.carrier);
  impl_->disableCollision(carrier, id);

  JPH::HingeConstraintSettings hinge;
  hinge.mSpace = JPH::EConstraintSpace::WorldSpace;
  hinge.mPoint1 = hinge.mPoint2 = JPH::RVec3(desc.pivot.x, desc.pivot.y, 0.f);
  hinge.mHingeAxis1 = hinge.mHingeAxis2 = JPH::Vec3::sAxisZ();
  hinge.mNormalAxis1 = hinge.mNormalAxis2 = JPH::Vec3::sAxisX();
  const JPH::Ref<JPH::Constraint> constraint = impl_->createLink(hinge, carrier, id);

  // Bezwładność względem osi obrotu: I_środka + m·d² (środek masy może leżeć poza osią).
  const JPH::Vec3 com = impl_->bodies().GetCenterOfMassPosition(id);
  const float dx = com.GetX() - desc.pivot.x, dy = com.GetY() - desc.pivot.y;
  // WZÓR: twierdzenie Steinera: I = I_sm + m * d²
  const float inertia = mass.mInertia(2, 2) + mass.mMass * (dx * dx + dy * dy);

  const Vec2 pivot = carrier.IsInvalid() ? desc.pivot : impl_->pointToLocal(carrier, desc.pivot);
  impl_->axles.push_back({id, constraint, pivot, inertia, carrier});
  return {static_cast<int>(impl_->axles.size() - 1)};
}

bool PhysicsWorld::addGearMesh(AxleRef a, int teethA, AxleRef b, int teethB) {
  if (a.index < 0 || b.index < 0 || a.index == b.index || teethA <= 0 || teethB <= 0) return false;
  const Impl::Axle& axleA = impl_->axles[a.index];
  const Impl::Axle& axleB = impl_->axles[b.index];
  if (axleA.carrier != axleB.carrier) return false;
  if ((axleA.pivot - axleB.pivot).length() < kSamePivot) return false;
  MeshConstraintSettings mesh;
  mesh.mNumVelocityStepsOverride = kMeshVelocitySteps;
  mesh.mTeeth1 = teethA;
  mesh.mTeeth2 = teethB;
  mesh.mPivot1 = JPH::Vec3(axleA.pivot.x, axleA.pivot.y, 0.f);
  mesh.mPivot2 = JPH::Vec3(axleB.pivot.x, axleB.pivot.y, 0.f);
  mesh.mCarrier = axleA.carrier;
  mesh.mLocks = &impl_->system.GetBodyLockInterfaceNoLock();
  JPH::TwoBodyConstraint* c = impl_->bodies().CreateConstraint(&mesh, axleA.id, axleB.id);
  if (c == nullptr) return false;
  impl_->system.AddConstraint(c);
  impl_->meshes.push_back({a.index, b.index, -static_cast<double>(teethA) / teethB, static_cast<MeshConstraint*>(c)});
  return true;
}

void PhysicsWorld::applyAxleTorque(AxleRef a, float torqueNm) {
  if (impl_->frozen(impl_->axles[a.index].id)) return;
  impl_->bodies().AddTorque(impl_->axles[a.index].id, JPH::Vec3(0.f, 0.f, torqueNm));
}

float PhysicsWorld::axleRelativeOmega(AxleRef a) const {
  const Impl::Axle& axle = impl_->axles[a.index];
  const float omega = impl_->bodies().GetAngularVelocity(axle.id).GetZ();
  return axle.carrier.IsInvalid() ? omega : omega - impl_->bodies().GetAngularVelocity(axle.carrier).GetZ();
}
float PhysicsWorld::axleAngle(AxleRef a) const {
  return angleAroundZ(impl_->bodies().GetRotation(impl_->axles[a.index].id));
}

// WZÓR: moment bezwładności zredukowany przekładni: I_zr = suma I_k * p_k² (p = przełożenie)
float PhysicsWorld::axleEffectiveInertia(AxleRef start) const {
  // przełożenie każdej osi względem startowej, przejście wszerz po grafie zazębień
  std::vector<double> factor(impl_->axles.size(), std::numeric_limits<double>::quiet_NaN());
  std::vector<int> queue{start.index};
  factor[start.index] = 1.0;
  for (size_t q = 0; q < queue.size(); ++q) {
    const int u = queue[q];
    for (const Impl::Mesh& m : impl_->meshes) {
      if (m.a != u && m.b != u) continue;
      const int v = m.a == u ? m.b : m.a;
      const double f = m.a == u ? factor[u] * m.ratio : factor[u] / m.ratio;
      if (std::isnan(factor[v])) {
        factor[v] = f;
        queue.push_back(v);
      } else if (std::abs(factor[v] - f) > 1e-6 * std::max(1.0, std::abs(f))) {
        return std::numeric_limits<float>::infinity();  // zakleszczony cykl
      }
    }
  }
  double inertia = 0.0;
  for (int k : queue) inertia += impl_->axles[k].inertiaAboutPivot * factor[k] * factor[k];
  return static_cast<float>(inertia);
}
Vec2 PhysicsWorld::axlePivot(AxleRef a) const {
  const Impl::Axle& axle = impl_->axles[a.index];
  return axle.carrier.IsInvalid() ? axle.pivot : impl_->pointToWorld(axle.carrier, axle.pivot);
}
BodyRef PhysicsWorld::axleBody(AxleRef a) const { return toRef(impl_->axles[a.index].id); }
BodyRef PhysicsWorld::axleCarrier(AxleRef a) const { return toRef(impl_->axles[a.index].carrier); }
bool PhysicsWorld::axleFrozen(AxleRef a) const { return impl_->frozen(impl_->axles[a.index].id); }

Vec2 PhysicsWorld::bodyPosition(BodyRef b) const {
  return toVec2(JPH::Vec3(impl_->bodies().GetPosition(toId(b))));
}
float PhysicsWorld::bodyAngle(BodyRef b) const {
  return angleAroundZ(impl_->bodies().GetRotation(toId(b)));
}

bool PhysicsWorld::overlapsMoving(Vec2 center, Vec2 halfExtents) const {
  return impl_->overlapsBox(center, halfExtents, 0.f, JPH::SpecifiedBroadPhaseLayerFilter(layers::kBpMoving),
                            layers::MovingLayers(), JPH::BodyFilter());
}

bool PhysicsWorld::overlapsFromBody(BodyRef carrier, Vec2 center, Vec2 halfExtents, float angleRad) const {
  const JPH::BodyID id = toId(carrier);
  return impl_->overlapsBox(center, halfExtents, angleRad, JPH::BroadPhaseLayerFilter(),
                            layers::SensorLayers(impl_->bodies().GetObjectLayer(id)),
                            SensorBodyFilter(id, *impl_->collisionPairs));
}

void PhysicsWorld::setSubsteps(int n) { impl_->substeps = std::max(n, 1); }

void PhysicsWorld::setGravity(double metersPerS2) {
  if (!std::isfinite(metersPerS2)) throw std::invalid_argument("grawitacja musi być liczbą skończoną");
  impl_->gravity = metersPerS2;
  impl_->system.SetGravity(JPH::Vec3(0.f, static_cast<float>(-metersPerS2), 0.f));
}

double PhysicsWorld::gravity() const { return impl_->gravity; }

void PhysicsWorld::setKillPlane(float y) { impl_->killY = y; }

void PhysicsWorld::setPinDamping(double c) { impl_->pinDamping = std::max(c, 0.0); }
double PhysicsWorld::pinFrictionJ() const { return impl_->pinFrictionJ; }

void PhysicsWorld::step(float dt) {
  if (impl_->pinDamping > 0.0 && dt > 0.f) {
    // moment tarcia z prędkości na początku kroku; praca c·Δω²·dt trafia do bilansu
    for (const Impl::Pin& p : impl_->pins) {
      if (p.broken) continue;
      const auto* hinge = static_cast<const JPH::TwoBodyConstraint*>(p.hinge.GetPtr());
      const JPH::Body* a = hinge->GetBody1();
      const JPH::Body* b = hinge->GetBody2();
      if (a->IsActive() == false && b->IsActive() == false) continue;
      const double rel = static_cast<double>(a->GetAngularVelocity().GetZ()) - b->GetAngularVelocity().GetZ();
      // WZÓR: tarcie lepkie w sworzniu: M = c * Δω, moc strat P = c * Δω²
      const float torque = static_cast<float>(impl_->pinDamping * rel);
      if (a->IsDynamic()) impl_->bodies().AddTorque(a->GetID(), JPH::Vec3(0.f, 0.f, -torque));
      if (b->IsDynamic()) impl_->bodies().AddTorque(b->GetID(), JPH::Vec3(0.f, 0.f, torque));
      impl_->pinFrictionJ += impl_->pinDamping * rel * rel * dt;
    }
  }
  impl_->system.Update(dt, impl_->substeps, &impl_->tempAllocator, &impl_->jobSystem);
  if (dt > 0.f) impl_->updatePins(dt / static_cast<float>(impl_->substeps));
  // Zabezpieczenie: zatrzymana bryła, którą coś jednak obudziło, wraca do pozy z chwili zatrzymania.
  for (const auto& [raw, pose] : impl_->frozenPose) {
    const JPH::BodyID id(raw);
    if (!impl_->bodies().IsActive(id)) continue;
    impl_->bodies().SetPositionAndRotation(id, pose.position, pose.rotation, JPH::EActivation::DontActivate);
    impl_->bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    impl_->bodies().DeactivateBody(id);
  }
  if (std::isfinite(impl_->killY)) {
    for (JPH::BodyID id : impl_->movingBodies) {
      if (impl_->frozenEnergy.contains(id.GetIndexAndSequenceNumber())) continue;
      if (impl_->bodies().GetPosition(id).GetY() >= impl_->killY) continue;
      impl_->freezeGroup(id);
    }
  }
}

double PhysicsWorld::kineticEnergy() const {
  double energy = 0.0;
  for (JPH::BodyID id : impl_->movingBodies) {
    if (impl_->frozenEnergy.contains(id.GetIndexAndSequenceNumber())) continue;  // zatrzymana: prędkość zerowa
    energy += impl_->bodyKinetic(id);
  }
  return energy;
}

double PhysicsWorld::mechanicalEnergy() const {
  double energy = 0.0;
  for (JPH::BodyID id : impl_->movingBodies) {
    const auto frozen = impl_->frozenEnergy.find(id.GetIndexAndSequenceNumber());
    energy += frozen != impl_->frozenEnergy.end() ? frozen->second : impl_->bodyEnergy(id);
  }
  for (const Impl::Slider& s : impl_->sliders) {  // energia sprężysta ½kx²
    if (s.stiffness <= 0.f) continue;
    const double x = impl_->sliderOffset(s);
    // WZÓR: energia sprężystości: E = ½ * k * x²
    energy += 0.5 * s.stiffness * x * x;
  }
  return energy;
}

}  // namespace sim

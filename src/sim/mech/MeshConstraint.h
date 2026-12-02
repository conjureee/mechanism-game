// MeshConstraint: zazębienie kół (nagłówek wewnętrzny PhysicsWorld).

#pragma once

// Zazębienie dwóch kół na wspólnym nośniku. Nagłówek wewnętrzny, tylko dla PhysicsWorld.cpp.
// Więź trzyma w zerze składową styczną prędkości względnej w punkcie styku kół. Taki warunek działa w każdym
// układzie odniesienia: na obracającym się nośniku daje r₁(ω₁ − Ω) + r₂(ω₂ − Ω) = 0, a reakcja wraca na nośnik
// przez zawiasy osi. Punkt styku dzieli linię środków w stosunku z₁ : z₂.
// Linia środków i promienie podziałowe są stałe w układzie nośnika, nie liczone z bieżących położeń brył. Zawias
// zostaje w tyle za nośnikiem o ułamek milimetra (przyspieszenie dośrodkowe, rząd dt²). Promienie z takich położeń
// nie sumowałyby się do odległości osi na nośniku, a błąd przełożenia wyniósłby 4Ω·δ/d.

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/BodyLockInterface.h>
#include <Jolt/Physics/Constraints/ConstraintPart/AxisConstraintPart.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

namespace sim {

class MeshConstraintSettings final : public JPH::TwoBodyConstraintSettings {
public:
  JPH::TwoBodyConstraint* Create(JPH::Body& body1, JPH::Body& body2) const override;

  int mTeeth1 = 1, mTeeth2 = 1;
  JPH::Vec3 mPivot1 = JPH::Vec3::sZero(), mPivot2 = JPH::Vec3::sAxisX();  // osie w układzie nośnika
  JPH::BodyID mCarrier;                           // nieważny: osie stoją w świecie
  const JPH::BodyLockInterface* mLocks = nullptr;  // do odczytu obrotu nośnika
};

// Początek układu każdej z brył leży na osi jej zawiasu (tak tworzy je PhysicsWorld::addAxle).
class MeshConstraint final : public JPH::TwoBodyConstraint {
public:
  MeshConstraint(JPH::Body& body1, JPH::Body& body2, const MeshConstraintSettings& settings);

  JPH::EConstraintSubType GetSubType() const override { return JPH::EConstraintSubType::User1; }
  void NotifyShapeChanged(const JPH::BodyID&, JPH::Vec3Arg) override {}
  void SetupVelocityConstraint(float deltaTime) override;
  void ResetWarmStart() override;
  void WarmStartVelocityConstraint(float warmStartImpulseRatio) override;
  bool SolveVelocityConstraint(float deltaTime) override;
  bool SolvePositionConstraint(float deltaTime, float baumgarte) override;
#ifdef JPH_DEBUG_RENDERER
  void DrawConstraint(JPH::DebugRenderer*) const override {}
#endif
  void SaveState(JPH::StateRecorder& stream) const override;
  void RestoreState(JPH::StateRecorder& stream) override;
  JPH::Ref<JPH::ConstraintSettings> GetConstraintSettings() const override;
  JPH::Mat44 GetConstraintToBody1Matrix() const override { return JPH::Mat44::sIdentity(); }
  JPH::Mat44 GetConstraintToBody2Matrix() const override { return JPH::Mat44::sIdentity(); }

  // Siła styczna z ostatniego podkroku, N. Jolt trzyma impuls tylko z tego podkroku.
  float force() const;

private:
  void calculateProperties();
  double toothPhase() const;  // z₁θ₁ᵣₑₗ + z₂θ₂ᵣₑₗ, rad; jeden ząb to 2π

  int teeth1_, teeth2_;
  JPH::Vec3 pivot1_, pivot2_;
  JPH::BodyID carrier_;  // czytany bez blokad w solverze: zakłada JobSystemSingleThreaded
  const JPH::BodyLockInterface* locks_;
  double phaseAtStart_ = 0.0;

  JPH::Vec3 lineInCarrier_ = JPH::Vec3::sAxisX();  // jednostkowy, od osi 1 do osi 2
  float pitchRadius1_ = 0.f, pitchRadius2_ = 0.f;

  JPH::Vec3 tangent_ = JPH::Vec3::sAxisY();
  float lastDeltaTime_ = 0.f;
  JPH::AxisConstraintPart part_;
};

}  // namespace sim

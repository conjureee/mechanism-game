// Więz zazębienia dwóch kół.

#include "sim/mech/MeshConstraint.h"

#include <cfloat>
#include <cmath>

#include <Jolt/Physics/StateRecorder.h>

#include "core/Units.h"

namespace sim {

namespace {

double angleAroundZ(JPH::QuatArg q) { return 2.0 * std::atan2(static_cast<double>(q.GetZ()), static_cast<double>(q.GetW())); }

}  // namespace

JPH::TwoBodyConstraint* MeshConstraintSettings::Create(JPH::Body& body1, JPH::Body& body2) const {
  return new MeshConstraint(body1, body2, *this);
}

MeshConstraint::MeshConstraint(JPH::Body& body1, JPH::Body& body2, const MeshConstraintSettings& settings)
    : JPH::TwoBodyConstraint(body1, body2, settings),
      teeth1_(settings.mTeeth1),
      teeth2_(settings.mTeeth2),
      pivot1_(settings.mPivot1),
      pivot2_(settings.mPivot2),
      carrier_(settings.mCarrier),
      locks_(settings.mLocks) {
  const JPH::Vec3 line = pivot2_ - pivot1_;
  const float distance = line.Length();
  lineInCarrier_ = line / distance;
  pitchRadius1_ = distance * static_cast<float>(teeth1_) / static_cast<float>(teeth1_ + teeth2_);
  pitchRadius2_ = distance - pitchRadius1_;
  phaseAtStart_ = toothPhase();
}

// WZÓR: warunek zazębienia kół: z1 * θ1 + z2 * θ2 = const (przełożenie ω2/ω1 = -z1/z2)
// Faza z obrotów zawiniętych do pełnego kąta: zawinięcie θ o 2π zmienia ją o z·2π, czyli o całą liczbę zębów.
// Reszta z dzielenia przez 2π jest więc ciągła także przy przełożeniu niecałkowitym.
double MeshConstraint::toothPhase() const {
  JPH::Quat rotation1 = mBody1->GetRotation(), rotation2 = mBody2->GetRotation();
  if (!carrier_.IsInvalid()) {
    const JPH::Quat toCarrier = locks_->TryGetBody(carrier_)->GetRotation().Conjugated();
    rotation1 = toCarrier * rotation1;
    rotation2 = toCarrier * rotation2;
  }
  return teeth1_ * angleAroundZ(rotation1) + teeth2_ * angleAroundZ(rotation2);
}

void MeshConstraint::calculateProperties() {
  const JPH::Vec3 line =
      carrier_.IsInvalid() ? lineInCarrier_ : locks_->TryGetBody(carrier_)->GetRotation() * lineInCarrier_;
  tangent_ = JPH::Vec3(-line.GetY(), line.GetX(), 0.f);
  const JPH::Vec3 contact1 = JPH::Vec3(mBody1->GetPosition()) + line * pitchRadius1_;
  const JPH::Vec3 contact2 = JPH::Vec3(mBody2->GetPosition()) - line * pitchRadius2_;
  const JPH::Vec3 r1 = contact1 - JPH::Vec3(mBody1->GetCenterOfMassPosition());
  const JPH::Vec3 r2 = contact2 - JPH::Vec3(mBody2->GetCenterOfMassPosition());
  part_.CalculateConstraintProperties(*mBody1, r1, *mBody2, r2, tangent_);
}

void MeshConstraint::SetupVelocityConstraint(float deltaTime) {
  lastDeltaTime_ = deltaTime;
  calculateProperties();
}

void MeshConstraint::ResetWarmStart() { part_.Deactivate(); }

void MeshConstraint::WarmStartVelocityConstraint(float warmStartImpulseRatio) {
  part_.WarmStart(*mBody1, *mBody2, tangent_, warmStartImpulseRatio);
}

bool MeshConstraint::SolveVelocityConstraint(float) {
  return part_.SolveVelocityConstraint(*mBody1, *mBody2, tangent_, -FLT_MAX, FLT_MAX);
}

// Korekta dryfu: pozycyjna, z fazy zębów względem nośnika. Nie dodaje pędu, więc nie tworzy energii i nie wpływa
// na impuls, z którego liczona jest siła. Współczynnik Baumgartego 0,2 to domyślne PhysicsSettings::mBaumgarte.
bool MeshConstraint::SolvePositionConstraint(float, float baumgarte) {
  calculateProperties();
  if (!part_.IsActive()) return false;
  const double error = std::remainder(toothPhase() - phaseAtStart_, 2.0 * kPi);
  // Jolt liczy C wzdłuż osi od bryły 1 do 2, a przyrost fazy to ruch przeciwny.
  const float arcPerPhase = pitchRadius1_ / static_cast<float>(teeth1_);
  const float c = -arcPerPhase * static_cast<float>(error);
  return part_.SolvePositionConstraint(*mBody1, *mBody2, tangent_, c, baumgarte);
}

void MeshConstraint::SaveState(JPH::StateRecorder& stream) const {
  JPH::TwoBodyConstraint::SaveState(stream);
  part_.SaveState(stream);
  stream.Write(lastDeltaTime_);
}

void MeshConstraint::RestoreState(JPH::StateRecorder& stream) {
  JPH::TwoBodyConstraint::RestoreState(stream);
  part_.RestoreState(stream);
  stream.Read(lastDeltaTime_);
}

JPH::Ref<JPH::ConstraintSettings> MeshConstraint::GetConstraintSettings() const {
  auto* settings = new MeshConstraintSettings;
  ToConstraintSettings(*settings);
  settings->mTeeth1 = teeth1_;
  settings->mTeeth2 = teeth2_;
  settings->mPivot1 = pivot1_;
  settings->mPivot2 = pivot2_;
  settings->mCarrier = carrier_;
  settings->mLocks = locks_;
  return settings;
}

// WZÓR: siła z impulsu: F = J / Δt
float MeshConstraint::force() const {
  return lastDeltaTime_ > 0.f ? std::abs(part_.GetTotalLambda()) / lastDeltaTime_ : 0.f;
}

}  // namespace sim

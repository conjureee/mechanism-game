// Tempo biegu: liczba kroków symulacji na klatkę.

#pragma once

namespace game {

// Tempo biegu: zmienia tylko liczbę kroków symulacji na klatkę, nigdy samego kroku (sim::kStepDt).
// Pauza nie jest tempem: to osobny stan aplikacji (zero kroków), a tempo zostaje to, do którego wrócimy.
enum class SimSpeed { Sixteenth, Quarter, Full };

// Ułamek czasu rzeczywistego, o jaki posuwa się symulacja.
constexpr double speedFactor(SimSpeed s) {
  switch (s) {
    case SimSpeed::Sixteenth: return 1.0 / 16.0;
    case SimSpeed::Quarter: return 0.25;
    case SimSpeed::Full: return 1.0;
  }
  return 1.0;
}

// Ile kroków stałych (stepDt) wypada na klatkę trwającą frameSeconds przy danym tempie. `accumulator` to reszta
// czasu przechodząca między klatkami (po wywołaniu < stepDt); N klatek daje ⌊N·dt·f/stepDt⌋ kroków. Czysta funkcja:
// tempo zmienia tylko liczbę kroków na klatkę, nigdy stepDt.
inline int stepsForFrame(double& accumulator, double frameSeconds, SimSpeed speed, double stepDt, int maxSteps) {
  accumulator += frameSeconds * speedFactor(speed);
  int steps = 0;
  while (accumulator >= stepDt - 1e-12 && steps < maxSteps) {
    accumulator -= stepDt;
    ++steps;
  }
  if (accumulator > stepDt) accumulator = stepDt;
  return steps;
}

}  // namespace game

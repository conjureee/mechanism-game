// Węzeł cieplny: krok niejawnego Eulera.

#include "sim/thermal/Thermal.h"

namespace sim {

void stepThermal(ThermalNode& node, double powerW, double ambientK, double dt) {
  const double c = node.heatCapacity, g = node.conductanceToAmbient;
  // WZÓR: bilans cieplny (pojemność skupiona): C * dT/dt = P - G * (T - T_ot)
  // Rozwiązany niejawną metodą Eulera.
  node.temperatureK = (c * node.temperatureK + dt * (powerW + g * ambientK)) / (c + dt * g);
}

}  // namespace sim

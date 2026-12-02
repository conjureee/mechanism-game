// ThermalNode: nagrzewanie i chłodzenie części.

#pragma once

namespace sim {

// Węzeł cieplny części: pojemność cieplna + chłodzenie do otoczenia.
struct ThermalNode {
  double heatCapacity;          // J/K
  double conductanceToAmbient;  // W/K
  double temperatureK;
};

// Jeden krok niejawnym Eulerem: T' = (C·T + dt·(P + G·T_ot)) / (C + dt·G).
// Stabilny dla każdego dt, części o małej pojemności (cienki przewód) nie oscylują.
void stepThermal(ThermalNode&, double powerW, double ambientK, double dt);

}  // namespace sim

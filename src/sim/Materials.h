// Materiały: gęstość, tarcie, sprężystość.

#pragma once

#include <cstdint>

namespace sim {

enum class MaterialId : uint8_t { Steel, Wood, Plastic, Rubber, Copper, Concrete };

// Jedna tabela materiałów dla całej gry.
struct Material {
  const char* name;      // nazwa w UI
  float density;         // kg/m³
  float friction;        // współczynnik tarcia (Jolt)
  float restitution;     // współczynnik sprężystości zderzeń (Jolt)
  double resistivity;    // Ω·m
  double specificHeat;   // J/(kg·K)
};

const Material& material(MaterialId);

}  // namespace sim

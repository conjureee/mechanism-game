// Tabela materiałów.

#include "sim/Materials.h"

namespace sim {

namespace {
// kolejność jak w MaterialId
constexpr Material kMaterials[] = {
    {"stal", 7850.f, 0.5f, 0.3f, 1.43e-7, 490.0},
    {"drewno", 700.f, 0.5f, 0.4f, 1e12, 1700.0},
    {"plastik", 1410.f, 0.3f, 0.4f, 1e14, 1460.0},
    {"guma", 1100.f, 0.9f, 0.7f, 1e13, 2000.0},
    {"miedź", 8960.f, 0.4f, 0.3f, 1.68e-8, 385.0},
    {"beton", 2400.f, 0.6f, 0.2f, 1e9, 880.0},
};
}  // namespace

const Material& material(MaterialId id) { return kMaterials[static_cast<int>(id)]; }

}  // namespace sim

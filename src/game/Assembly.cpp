// Składanie symulacji z poziomu i rozwiązania (części -> elementy obwodu i bryły).

#include "game/Assembly.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Units.h"
#include "game/LevelIo.h"
#include "game/Machine.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"

namespace game {

bool hasMovingBodies(const Level& level, const Solution& solution) {
  for (const PlacedPart* p : allParts(level, solution)) {
    const PartType* t = findPartType(p->type);
    if (t != nullptr && t->category == PartCategory::Mechanical) return true;
  }
  return false;
}

namespace {

constexpr double kMinWireLength = 0.01;  // przewód o zerowej długości nie ma pojemności cieplnej

// Koło czerpakowe przy rotationQuarter = 0: ramię w dół, kubełek otwarty w stronę −x.
std::vector<sim::AxleBox> bucketWheelBoxes() {
  using sim::MaterialId;
  return {
      {{0.010f, 0.1275f}, {0.0f, -0.1275f}, 0.f, MaterialId::Wood},  // ramię
      {{0.050f, 0.005f}, {0.0f, -0.255f}, 0.f, MaterialId::Wood},    // ścianka wewnętrzna
      {{0.050f, 0.005f}, {0.0f, -0.345f}, 0.f, MaterialId::Wood},    // ścianka zewnętrzna
      {{0.005f, 0.050f}, {0.045f, -0.300f}, 0.f, MaterialId::Wood},  // dno kubełka
  };
}

// Kształty części przykręconej do bryły maszyny, w układzie bryły o początku `origin`.
void appendBodyShapes(sim::MachineBodyDesc& desc, const PlacedPart& p, const PartType& type) {
  const Vec2 at = p.pos - desc.origin;
  const float mass = static_cast<float>(partMass(type, p));
  const auto box = [&](Vec2 offset, Vec2 half, float angle, float m, sim::MaterialId material) {
    sim::BodyShape s{};
    s.offset = offset;
    s.half = half;
    s.angle = angle;
    s.mass = m;
    s.material = material;
    desc.shapes.push_back(s);
  };
  switch (type.kind) {
    case PartKind::Beam: {
      const auto [a, b] = beamEnds(p);
      const Vec2 d = b - a;
      box((a + b) * 0.5f - desc.origin, {d.length() * 0.5f, static_cast<float>(kBeamSide / 2.0)}, std::atan2(d.y, d.x),
          mass, type.material);
      return;
    }
    case PartKind::Gear:
    case PartKind::Wheel:
    case PartKind::Lever:
    case PartKind::BucketWheel: {
      // Przykręcona część osiowa: te same kształty, nieruchome na bryle. partMass dzielone po polach kształtów.
      // extraInertia (wirnik) mają tylko silniki, a przykręcony silnik zostawia wał osią, tam zostaje wirnik.
      const sim::AxleDesc shapes = axleShapes(p);
      double area = 0.0;
      for (const sim::AxleDisc& d : shapes.discs) area += kPi * d.radius * d.radius;
      for (const sim::AxleBox& b : shapes.boxes) area += 4.0 * b.halfExtents.x * b.halfExtents.y;
      const auto share = [&](double shapeArea) { return static_cast<float>(mass * shapeArea / area); };
      for (const sim::AxleDisc& d : shapes.discs) {
        sim::BodyShape s{};
        s.offset = at + d.offset;
        s.radius = d.radius;
        s.mass = share(kPi * d.radius * d.radius);
        s.material = d.material;
        desc.shapes.push_back(s);
      }
      for (const sim::AxleBox& b : shapes.boxes) {
        box(at + b.offset, b.halfExtents, b.angle, share(4.0 * b.halfExtents.x * b.halfExtents.y), b.material);
      }
      return;
    }
    case PartKind::Ball: {
      sim::BodyShape s{};
      s.offset = at;
      s.radius = type.radius;
      s.mass = mass;
      s.material = type.material;
      desc.shapes.push_back(s);
      return;
    }
    case PartKind::Spring:
    case PartKind::Piston: {
      // Podstawa albo prowadnica; ruchoma płytka / tłok to osobna bryła na prowadnicy, więc jej masy tu nie liczymy.
      const SliderGeometry g = sliderGeometry(p);
      const Vec2 h = g.slider.halfExtents;
      const float slider = sim::material(g.slider.material).density * 4.f * h.x * h.y * sim::kDepth;
      box(g.baseCenter - desc.origin, g.baseHalf, 0.f, std::max(mass - slider, 1e-3f), type.material);
      return;
    }
    default:  // silnik (obudowa; wał zostaje osią), akumulator, ciężarek, przełączniki…
      box(at, footprintHalf(type, p), 0.f, mass, type.material);
      return;
  }
}

using PartsById = std::map<int, std::pair<const PlacedPart*, const PartType*>>;

// Złącza w biegu. Sworzeń: każda bryła złącza na zawiasie do pierwszej (bryła maszyny przed osią i ciałem),
// zakotwiony także do świata; oś, której zawiasem do nośnika jest ten sworzeń, nie dostaje drugiego. Śruba spina
// części w bryłę już przy grupowaniu. Każda para brył złącza przestaje się zderzać (węzły kratownic nachodzą).
void addJointLinks(sim::PhysicsWorld& physics, const MachinePlan& plan, const std::vector<Joint>& joints,
                   const PartsById& byId, SimBindings& b) {
  struct Member {
    int partId;
    sim::BodyRef body;
    int axle = -1;  // indeks w plan.axles, gdy ciałem jest oś
  };
  for (const Joint& j : joints) {
    std::vector<Member> members;
    for (int id : j.parts) {
      if (byId.count(id) == 0) continue;
      Member m{id, sim::kWorldBody};
      if (const auto g = b.machineBodies.find(id); g != b.machineBodies.end()) {
        m.body = g->second;
      } else if (const auto a = b.axles.find(id); a != b.axles.end()) {
        m.body = physics.axleBody(a->second);
        m.axle = plan.axleOf.at(id);
      } else if (const auto f = b.bodies.find(id); f != b.bodies.end()) {
        m.body = f->second;
      } else if (const auto s = b.sliders.find(id); s != b.sliders.end()) {
        m.body = physics.sliderBody(s->second);
      } else {
        continue;
      }
      const bool seen =
          std::any_of(members.begin(), members.end(), [&](const Member& o) { return o.body.raw == m.body.raw; });
      if (!seen) members.push_back(m);
    }
    for (size_t x = 0; x < members.size(); ++x) {
      for (size_t y = x + 1; y < members.size(); ++y) physics.disableCollision(members[x].body, members[y].body);
    }
    if (j.kind != JointKind::Pin || members.empty()) continue;

    std::stable_partition(members.begin(), members.end(), [](const Member& m) { return m.axle < 0; });
    std::stable_partition(members.begin(), members.end(),
                          [&](const Member& m) { return b.machineBodies.count(m.partId) != 0; });
    const PartType& firstType = *byId.at(members.front().partId).second;
    std::vector<sim::PinRef>& pins = b.jointPins[j.id];
    const bool firstIsAxle = members.front().axle >= 0;
    const auto hingedHere = [&](const Member& m) { return m.axle >= 0 && plan.axles[m.axle].carrierJoint == j.id; };
    // zakotwiona bryła stoi: sworzeń między nią a światem albo drugą zakotwioną nic nie trzyma
    const auto isStatic = [&](const Member& m) {
      const auto g = plan.groupOf.find(m.partId);
      return b.machineBodies.count(m.partId) != 0 && g != plan.groupOf.end() && plan.groups[g->second].anchored;
    };
    const bool firstStatic = isStatic(members.front());
    if (j.anchored && !firstStatic && !(firstIsAxle && hingedHere(members.front()))) {
      pins.push_back(physics.addPin(members.front().body, sim::kWorldBody, j.pos,
                                    static_cast<float>(pinBreakForce(firstType, nullptr))));
    }
    for (size_t k = 1; k < members.size(); ++k) {
      if (hingedHere(members[k])) continue;  // oś ma już zawias do nośnika w tym punkcie
      if (firstStatic && isStatic(members[k])) continue;
      const PartType& type = *byId.at(members[k].partId).second;
      pins.push_back(physics.addPin(members.front().body, members[k].body, j.pos,
                                    static_cast<float>(pinBreakForce(firstType, &type))));
    }
  }
}

float ownAngle(const PlacedPart& p) {
  const PartType* type = findPartType(p.type);
  const bool isBeam = type != nullptr && type->kind == PartKind::Beam;
  const double beam = isBeam ? paramValue(*type, p, "angle_deg") * kPi / 180.0 : 0.0;
  return static_cast<float>(p.rotationQuarter * kPi / 2 + beam);
}

}  // namespace

PartPose partPose(const PlacedPart& p) { return {p.pos, ownAngle(p)}; }

PartPose partPose(const sim::Simulation& sim, const SimBindings& b, const PlacedPart& p) {
  const sim::PhysicsWorld& w = sim.physics();
  const PartPose built = partPose(p);
  if (const auto it = b.machineBodies.find(p.id); it != b.machineBodies.end()) {
    const float angle = w.bodyAngle(it->second);
    return {w.bodyPosition(it->second) + b.partLocal.at(p.id).rotated(angle), built.angle + angle};
  }
  if (const auto it = b.axles.find(p.id); it != b.axles.end()) {
    const PartType* type = findPartType(p.type);
    if (type != nullptr && type->kind == PartKind::Motor) {  // obudowa stoi; z nośnikiem obraca się z nim
      const sim::BodyRef carrier = w.axleCarrier(it->second);
      return {w.axlePivot(it->second), built.angle + (carrier.raw == sim::kWorldBody.raw ? 0.f : w.bodyAngle(carrier))};
    }
    return {w.axlePivot(it->second), built.angle + w.axleAngle(it->second)};
  }
  if (const auto it = b.bodies.find(p.id); it != b.bodies.end()) {
    return {w.bodyPosition(it->second), built.angle + w.bodyAngle(it->second)};
  }
  return built;
}

Vec2 terminalWorldPos(const PlacedPart& p, int terminal) {
  const PartType* type = findPartType(p.type);
  return p.pos + rotateQuarter(type->terminals[terminal].offset, p.rotationQuarter);
}

Vec2 terminalWorldPos(const sim::Simulation& sim, const SimBindings& b, const PlacedPart& p, int terminal) {
  // zacisk jedzie z pozą części: przesunięcie i obrót względem trybu budowy (bryła, nośnik silnika)
  const PartType* type = findPartType(p.type);
  const PartPose pose = partPose(sim, b, p);
  const float turn = pose.angle - partPose(p).angle;
  return pose.pos + rotateQuarter(type->terminals[terminal].offset, p.rotationQuarter).rotated(turn);
}

namespace {
// Bryła, do której należy zacisk części (do rozpoznania „oba końce na jednej bryle”): bryła maszyny, ciało swobodne,
// nośnik silnika; reszta stoi w świecie.
uint32_t bodyOfPart(const sim::Simulation& sim, const SimBindings& b, const PlacedPart& p) {
  if (const auto it = b.machineBodies.find(p.id); it != b.machineBodies.end()) return it->second.raw;
  if (const auto it = b.axles.find(p.id); it != b.axles.end()) return sim.physics().axleCarrier(it->second).raw;
  if (const auto it = b.bodies.find(p.id); it != b.bodies.end()) return it->second.raw;
  if (const auto it = b.sliders.find(p.id); it != b.sliders.end()) return sim.physics().sliderBody(it->second).raw;
  return sim::kWorldBody.raw;
}
}  // namespace

std::vector<Vec2> wireWorldPath(const WireDef& w, const sim::Simulation& sim, const SimBindings& b, const Level& level,
                                const Solution& solution) {
  const PlacedPart *pa = nullptr, *pb = nullptr;
  for (const PlacedPart* p : allParts(level, solution)) {
    if (p->id == w.a.partId) pa = p;
    if (p->id == w.b.partId) pb = p;
  }
  if (pa == nullptr || pb == nullptr || findPartType(pa->type) == nullptr || findPartType(pb->type) == nullptr) {
    return w.path;
  }
  const Vec2 liveA = terminalWorldPos(sim, b, *pa, w.a.terminal);
  const Vec2 liveB = terminalWorldPos(sim, b, *pb, w.b.terminal);
  if (bodyOfPart(sim, b, *pa) != bodyOfPart(sim, b, *pb)) return {liveA, liveB};
  if (w.path.empty()) return w.path;
  // jedna bryła: transformacja bryły wyznaczona z zacisku a (przesunięcie i obrót względem trybu budowy)
  const float turn = partPose(sim, b, *pa).angle - partPose(*pa).angle;
  const Vec2 builtA = terminalWorldPos(*pa, w.a.terminal);
  std::vector<Vec2> out;
  out.reserve(w.path.size());
  for (Vec2 point : w.path) out.push_back(liveA + (point - builtA).rotated(turn));
  return out;
}

sim::LimitSwitchParams limitSwitchSensor(const PlacedPart& p) {
  const PartType* type = findPartType(p.type);
  const Vec2 offset{0.f, type->footprintHalf.y + 0.01f};
  const Vec2 half = p.rotationQuarter % 2 == 0 ? Vec2{0.03f, 0.01f} : Vec2{0.01f, 0.03f};
  return {p.pos + rotateQuarter(offset, p.rotationQuarter), half, p.normallyOpen};
}

SliderGeometry sliderGeometry(const PlacedPart& p) {
  const PartType* type = findPartType(p.type);
  SliderGeometry g;
  const Vec2 axis = rotateQuarter({0.f, 1.f}, p.rotationQuarter);
  const auto abs2 = [](Vec2 v) { return Vec2{std::abs(v.x), std::abs(v.y)}; };
  g.slider.axis = axis;
  g.slider.material = sim::MaterialId::Steel;
  g.slider.angle = static_cast<float>(p.rotationQuarter * kPi / 2);
  if (type != nullptr && type->kind == PartKind::Spring) {
    // podstawa na dole, płytka 4,5 cm nad środkiem; ugięcie do 8 cm, odbicie do 2 cm
    g.baseCenter = p.pos + axis * -0.055f;
    g.baseHalf = abs2(rotateQuarter({0.045f, 0.008f}, p.rotationQuarter));
    g.slider.start = p.pos + axis * 0.045f;
    g.slider.halfExtents = {0.04f, 0.006f};
    g.slider.minOffset = -0.08f;
    g.slider.maxOffset = 0.02f;
    g.slider.stiffness = static_cast<float>(paramValue(*type, p, "stiffness"));
    g.slider.damping = 0.05f;  // straty w sprężynie: kilka procent na okres
  } else if (type != nullptr && type->kind == PartKind::Piston) {
    // tłok 3 × 5 cm stali (0,24 kg) spoczywa na dnie prowadnicy; podnosi go to, co popchnie go od dołu, o skok
    const float stroke = static_cast<float>(paramValue(*type, p, "stroke"));
    g.baseCenter = p.pos;
    g.baseHalf = abs2(rotateQuarter({0.021f, stroke / 2.f + 0.03f}, p.rotationQuarter));
    g.slider.start = p.pos - axis * (stroke / 2.f);
    g.slider.halfExtents = {0.015f, 0.025f};
    g.slider.minOffset = 0.f;
    g.slider.maxOffset = stroke;
  }
  return g;
}

sim::AxleDesc axleShapes(const PlacedPart& p) {
  const PartType* type = findPartType(p.type);
  sim::AxleDesc desc{p.pos, {}, {}, static_cast<float>(type->rotorInertia)};
  switch (type->kind) {
    case PartKind::Gear:
      desc.discs.push_back({gearRadius(*type, p), {}, type->material});
      break;
    case PartKind::Wheel:
      desc.discs.push_back({wheelRadius(*type, p), {}, type->material});
      break;
    case PartKind::Motor:
      desc.discs.push_back({0.006f, {}, sim::MaterialId::Steel});  // wał
      break;
    case PartKind::Lever:
      desc.boxes.push_back({{static_cast<float>(paramValue(*type, p, "length") / 2.0), type->footprintHalf.y}, {},
                            static_cast<float>(p.rotationQuarter * kPi / 2), type->material});
      break;
    case PartKind::BucketWheel:
      for (sim::AxleBox box : bucketWheelBoxes()) {
        box.offset = rotateQuarter(box.offset, p.rotationQuarter);
        box.angle = static_cast<float>(p.rotationQuarter * kPi / 2);
        desc.boxes.push_back(box);
      }
      break;
    default:
      break;
  }
  return desc;
}

std::unique_ptr<sim::Simulation> buildSimulation(const Level& level, const Solution& solution,
                                                 SimBindings& b) {
  auto sim = std::make_unique<sim::Simulation>();
  sim->setAmbient(celsiusToKelvin(level.ambientC));
  sim::PhysicsWorld& physics = sim->physics();
  sim::Circuit& circuit = sim->circuit();

  physics.setGravity(level.gravity);
  physics.setSubsteps(level.physicsSubsteps);
  physics.setPinDamping(level.pinDamping);
  // bryła, która wypadła ze świata (przepaść, brak ścian), zostaje zatrzymana 20 m pod dolną granicą poziomu
  physics.setKillPlane(level.bounds.center.y - level.bounds.half.y - 20.f);

  for (const TerrainBox& t : level.terrain) {
    physics.addStaticBox(t.center, t.half, static_cast<float>(t.angleDeg * kPi / 180.0), t.material);
  }

  std::vector<std::pair<const PlacedPart*, const PartType*>> parts;
  for (const auto* list : {&level.fixedParts, &solution.parts}) {
    for (const PlacedPart& p : *list) {
      if (const PartType* type = findPartType(p.type)) parts.emplace_back(&p, type);
    }
  }
  std::map<int, std::pair<const PlacedPart*, const PartType*>> byId;
  for (const auto& pt : parts) byId[pt.first->id] = pt;
  const std::vector<Joint> joints = allJoints(level, solution);
  const MachinePlan plan = planMachines(allParts(level, solution), joints);

  // bryły maszyn: części skręcone śrubami (i pojedyncze belki) jako jedna bryła złożona
  std::vector<sim::BodyRef> groupBodies;
  for (const MachineGroup& g : plan.groups) {
    const PlacedPart& first = *byId.at(g.parts.front()).first;
    sim::MachineBodyDesc desc;
    desc.origin = first.pos;
    desc.isStatic = g.anchored;
    desc.layer = first.layer;
    for (int id : g.parts) appendBodyShapes(desc, *byId.at(id).first, *byId.at(id).second);
    const sim::BodyRef body = physics.addMachineBody(desc);
    groupBodies.push_back(body);
    for (int id : g.parts) {
      b.machineBodies[id] = body;
      b.partLocal[id] = byId.at(id).first->pos - desc.origin;
    }
  }

  // osie: części osiowe w tym samym miejscu tworzą jedno ciało, na zawiasie do świata albo do nośnika
  for (const AxlePlan& plannedAxle : plan.axles) {
    sim::AxleDesc desc{plannedAxle.pivot};
    desc.carrier = plannedAxle.carrierGroup == kWorldCarrier ? sim::kWorldBody : groupBodies[plannedAxle.carrierGroup];
    desc.layer = plannedAxle.parts.front()->layer;
    for (const PlacedPart* p : plannedAxle.parts) {
      const sim::AxleDesc shapes = axleShapes(*p);
      desc.discs.insert(desc.discs.end(), shapes.discs.begin(), shapes.discs.end());
      desc.boxes.insert(desc.boxes.end(), shapes.boxes.begin(), shapes.boxes.end());
      desc.extraInertia += shapes.extraInertia;
    }
    const sim::AxleRef axle = physics.addAxle(desc);
    for (const PlacedPart* p : plannedAxle.parts) b.axles[p->id] = axle;
  }

  // zazębienia: koła na różnych osiach o wspólnym nośniku w odległości r₁ + r₂, pary, które edytor znaczy kropką
  for (const GearMesh& m : findGearMeshes(allParts(level, solution), joints)) {
    const auto [pa, ta] = byId.at(m.a);
    const auto [pb, tb] = byId.at(m.b);
    const sim::AxleRef a = b.axles.at(pa->id), c = b.axles.at(pb->id);
    if (a.index != c.index && physics.addGearMesh(a, gearTeeth(*ta, *pa), c, gearTeeth(*tb, *pb))) {
      ++b.gearMeshCount;
    }
  }

  for (const auto& [p, type] : parts) {
    const auto group = b.machineBodies.find(p->id);
    const bool mounted = group != b.machineBodies.end();
    if (type->kind == PartKind::Ball && !mounted) {
      b.bodies[p->id] = physics.addBall(p->pos, type->radius, type->material, p->layer);
    }
    if (type->kind == PartKind::Weight && !mounted) {
      b.bodies[p->id] = physics.addBox(p->pos, footprintHalf(*type, *p), 0.f, type->material, p->layer);
    }
    if (type->kind == PartKind::Spring || type->kind == PartKind::Piston) {
      sim::SliderDesc desc = sliderGeometry(*p).slider;
      desc.layer = p->layer;
      if (mounted) desc.carrier = group->second;  // prowadnica przykręcona do bryły
      b.sliders[p->id] = physics.addSlider(desc);
    }
    if (p->id >= 100) b.playerPartNames[p->id] = std::string(type->displayName);
    for (int t = 0; t < static_cast<int>(type->terminals.size()); ++t) {
      b.terminals[{p->id, t}] = circuit.addNode();
    }
  }

  addJointLinks(physics, plan, joints, byId, b);

  struct Coupled {
    const PlacedPart* part;
    const PartType* type;
    sim::ComponentRef ref;
  };
  std::vector<Coupled> coils, radioLoops;  // cewki i pętle radiów do sprzężenia
  for (const auto& [p, type] : parts) {
    const auto node = [&](int t) { return b.terminals.at({p->id, t}); };
    switch (type->kind) {
      case PartKind::Battery:
        b.components[p->id] = sim->addBattery(node(0), node(1), batteryParams(*type, *p));
        b.batteries.insert(p->id);
        break;
      case PartKind::Motor:
        b.components[p->id] = sim->addMotor(node(0), node(1), b.axles.at(p->id), type->motor);
        break;
      case PartKind::Switch:
        b.components[p->id] = sim->addSwitch(node(0), node(1), p->closed);
        break;
      case PartKind::LimitSwitch:
        b.components[p->id] = sim->addLimitSwitch(node(0), node(1), limitSwitchSensor(*p));
        if (const auto body = b.machineBodies.find(p->id); body != b.machineBodies.end()) {
          sim->attachSwitchSensor(b.components[p->id], body->second);  // czujnik jedzie z bryłą
        }
        break;
      case PartKind::Resistor:
        b.components[p->id] = sim->addResistor(node(0), node(1), sim::ResistorParams{paramValue(*type, *p, "resistance")});
        break;
      case PartKind::Lamp: {
        sim::LampParams lamp;
        lamp.nominalPowerW = paramValue(*type, *p, "power");
        lamp.nominalVoltage = paramValue(*type, *p, "voltage");
        b.components[p->id] = sim->addLamp(node(0), node(1), lamp);
        break;
      }
      case PartKind::Led:
        b.components[p->id] = sim->addLed(node(0), node(1), sim::LedParams{});
        break;
      case PartKind::Diode:
        b.components[p->id] = sim->addDiode(node(0), node(1), type->diode);
        break;
      case PartKind::Bjt:  // zaciski C, B, E
        b.components[p->id] = sim->addBjt(node(0), node(1), node(2), type->bjt);
        break;
      case PartKind::Mosfet:  // zaciski G, D, S
        b.components[p->id] = sim->addMosfet(node(1), node(0), node(2), type->mosfet);
        break;
      case PartKind::OpAmp:  // zaciski +, −, out, V+, V−
        b.components[p->id] = sim->addOpAmp(node(0), node(1), node(2), node(3), node(4), type->opamp);
        break;
      case PartKind::Regulator:  // zaciski IN, GND, OUT
        b.components[p->id] = sim->addRegulator(node(0), node(1), node(2));
        break;
      case PartKind::Relay:
        // stycznik (4 zaciski) nie ma styku NC: jego koniec to osobny, niepodłączony węzeł
        b.components[p->id] = sim->addRelay(node(0), node(1), node(2), node(3),
                                            type->terminals.size() > 4 ? node(4) : circuit.addNode(), type->relay);
        break;
      case PartKind::Jumper:  // zworka: krótki drut 0,5 mm² nad płytką, opór praktycznie zerowy
        b.components[p->id] = sim->addWire(node(0), node(1), sim::WireParams{kMinWireLength, 0.5e-6});
        break;
      case PartKind::Inductor: {
        const double mh = paramValue(*type, *p, "inductance");
        b.components[p->id] = sim->addInductor(node(0), node(1), mh * 1e-3, inductorOhms(mh));
        coils.push_back({p, type, b.components[p->id]});
        break;
      }
      case PartKind::Transformer: {  // zaciski P1, P2, W1, W2; odczyt części = uzwojenie pierwotne
        const TransformerModel m = transformerModel(*type, *p);
        b.components[p->id] = sim->addInductor(node(0), node(1), m.primaryH, m.primaryOhms);
        const sim::ComponentRef secondary = sim->addInductor(node(2), node(3), m.secondaryH, m.secondaryOhms);
        sim->addCoupling(b.components[p->id], secondary, m.mutualH);
        break;
      }
      case PartKind::Radio: {  // pętla odbiorcza (cewka) zamknięta przez delikatne wejście
        const RadioModel m = radioModel(*type, *p);
        const sim::NodeId a = circuit.addNode(), c = circuit.addNode();
        radioLoops.push_back({p, type, sim->addInductor(a, c, m.loopHenry, m.loopOhms)});
        const double heatCapacity = m.criticalJ / (kRadioMaxTempK - celsiusToKelvin(20.0));
        b.components[p->id] =
            sim->addResistor(c, a, sim::ResistorParams{kRadioInputOhms, kRadioMaxTempK, heatCapacity, heatCapacity / kRadioCoolingTauS});
        b.radios.insert(p->id);
        break;
      }
      case PartKind::Fuse:
        b.components[p->id] = sim->addFuse(node(0), node(1), paramValue(*type, *p, "rating"));
        b.fuses.insert(p->id);
        break;
      case PartKind::PushButton:
        b.components[p->id] = sim->addPushButton(node(0), node(1), paramValue(*type, *p, "rating"));
        break;
      case PartKind::Bridge:  // zaciski ~1, +, −, ~2
        b.components[p->id] = sim->addBridgeRectifier(node(0), node(3), node(1), node(2), type->diode);
        break;
      case PartKind::DcSupply:  // zasilacz 12 V DC z zabezpieczeniem nadprądowym
      {
        sim::DcSupplyParams supply;
        supply.limitA = paramValue(*type, *p, "limit");
        b.components[p->id] = sim->addDcSupply(node(0), node(1), supply);
      }
        b.supplies.insert(p->id);
        break;
      case PartKind::AcSource:
        if (type->id == "transformer_9v_ac") {  // transformator 9 V AC z węzłem cieplnym
          b.components[p->id] = sim->addAcSupply(node(0), node(1), sim::AcSupplyParams{});
          break;
        }
        b.components[p->id] = sim->addAcSource(node(0), node(1), paramValue(*type, *p, "amplitude"),
                                               paramValue(*type, *p, "frequency"), kAcSourceOhms);
        break;
      case PartKind::Capacitor:
        b.components[p->id] =
            sim->addCapacitor(node(0), node(1), sim::CapacitorParams{paramValue(*type, *p, "capacitance") * 1e-6});
        break;
      case PartKind::WeldContact:  // ruchomy kawałek dojeżdża do stałego (wejście środowiska)
        b.components[p->id] = sim->addWeldContact(node(0), node(1), sim::WeldParams{});
        sim->scheduleWeldApproach(b.components[p->id], paramValue(*type, *p, "gap"), paramValue(*type, *p, "speed"));
        break;
      default:
        break;
    }
  }

  for (const Coupled& coil : coils) {  // każda cewka z każdą pętlą: M z odległości (dipol, oś wspólna)
    for (const Coupled& loop : radioLoops) {
      sim->addCoupling(coil.ref, loop.ref, radioMutual(*coil.type, *coil.part, *loop.type, *loop.part));
    }
  }

  // przyciski wciskane przez poziom (wejście środowiska)
  for (const ButtonPress& press : level.buttonPresses) {
    const auto it = b.components.find(press.partId);
    if (it != b.components.end()) sim->scheduleButtonPress(it->second, press.tOnS, press.tOffS);
  }

  for (const SourceOff& off : level.sourceSchedule) {  // zanik sieci
    const auto it = b.components.find(off.partId);
    if (it != b.components.end()) sim->scheduleSourceOff(it->second, off.tOffS);
  }

  for (const WireDef& w : solution.wires) {
    const sim::WireParams params{std::max(wireLength(w), kMinWireLength), w.crossSectionMm2 * 1e-6};
    b.wires[w.id] = sim->addWire(b.terminals.at({w.a.partId, w.a.terminal}),
                                 b.terminals.at({w.b.partId, w.b.terminal}), params);
  }
  if (level.board) {  // ścieżki PCB: przewody między otworami końców; otwór z nóżką to węzeł jej zacisku
    std::map<Hole, sim::NodeId> holeNodes;
    for (const auto& [hole, terminal] : terminalHoles(level, solution)) holeNodes[hole] = b.terminals.at(terminal);
    const auto nodeAt = [&](Hole h) {
      const auto it = holeNodes.find(h);
      return it != holeNodes.end() ? it->second : holeNodes.emplace(h, circuit.addNode()).first->second;
    };
    for (const Trace* trace : allTraces(level, solution)) {
      const Trace& t = *trace;
      if (t.cells.size() < 2) continue;
      b.traces[t.id] = sim->addWire(nodeAt(t.cells.front()), nodeAt(t.cells.back()), traceWireParams(*level.board, t));
    }
  }
  return sim;
}

namespace {
// Odległość punktu od odcinka osi belki.
double distanceToBeamAxis(const PlacedPart& beam, Vec2 world) {
  const auto [a, b] = beamEnds(beam);
  const Vec2 ab = b - a;
  const double len2 = static_cast<double>(ab.x) * ab.x + static_cast<double>(ab.y) * ab.y;
  const Vec2 ap = world - a;
  const double t = len2 > 0.0 ? std::clamp((static_cast<double>(ap.x) * ab.x + static_cast<double>(ap.y) * ab.y) / len2, 0.0, 1.0) : 0.0;
  const Vec2 nearest = a + Vec2{static_cast<float>(ab.x * t), static_cast<float>(ab.y * t)};
  return (world - nearest).length();
}
}  // namespace

bool partContains(const PlacedPart& p, Vec2 world) {
  const PartType* t = findPartType(p.type);
  if (t == nullptr) return false;
  if (t->kind == PartKind::Beam) return distanceToBeamAxis(p, world) <= kBeamJointTolerance;
  const Vec2 half = footprintHalf(*t, p);
  if (t->axleMounted && t->kind != PartKind::Motor) {
    return (world - p.pos).length() <= std::max(std::min(half.x, half.y), 0.04f);
  }
  // radio: obrys idzie za przesunięciem wariantu (shift wzdłuż osi cewki)
  const Vec2 c = t->kind == PartKind::Radio ? radioModel(*t, p).pos : p.pos;
  return std::abs(world.x - c.x) <= half.x && std::abs(world.y - c.y) <= half.y;
}

std::vector<ForceArrow> forceArrows(const sim::Simulation& sim, const SimBindings& bindings) {
  std::vector<ForceArrow> arrows;
  const sim::PhysicsWorld& physics = sim.physics();
  for (const auto& [jointId, pins] : bindings.jointPins) {
    for (const sim::PinRef& pin : pins) {
      if (physics.pinBroken(pin)) continue;
      const float newtons = physics.pinForce(pin);
      const Vec2 dir = physics.pinForceDirection(pin);
      if (newtons <= 0.f || dir.length() < 0.5f) continue;
      arrows.push_back({physics.pinPoint(pin), dir, newtons});
    }
  }
  return arrows;
}

std::vector<TorqueArrow> torqueArrows(const sim::Simulation& sim, const SimBindings& bindings, const Level& level,
                                      const Solution& solution) {
  std::vector<TorqueArrow> arrows;
  for (const PlacedPart* p : allParts(level, solution)) {
    const PartType* type = findPartType(p->type);
    if (type == nullptr || type->kind != PartKind::Motor) continue;
    const auto it = bindings.components.find(p->id);
    if (it == bindings.components.end()) continue;
    const sim::Readout ro = sim.readout(it->second);
    if (ro.broken || std::abs(ro.torque) < 1e-3) continue;
    arrows.push_back({partPose(sim, bindings, *p).pos, ro.torque});
  }
  return arrows;
}

std::optional<WeakPin> weakestPin(const sim::Simulation& sim, const SimBindings& bindings, float minRatio) {
  std::optional<WeakPin> best;
  const sim::PhysicsWorld& physics = sim.physics();
  for (const auto& [jointId, pins] : bindings.jointPins) {
    for (const sim::PinRef& pin : pins) {
      const float limit = physics.pinLimit(pin);
      if (physics.pinBroken(pin) || limit <= 0.f) continue;
      const float ratio = physics.pinForce(pin) / limit;
      if (ratio >= minRatio && (!best || ratio > best->ratio)) best = WeakPin{physics.pinPoint(pin), ratio, jointId};
    }
  }
  return best;
}

StressMap stressMap(const sim::Simulation& sim, const SimBindings& bindings, const Level& level, const Solution& solution) {
  StressMap map;
  const sim::PhysicsWorld& physics = sim.physics();
  for (const Joint& j : allJoints(level, solution)) {
    const auto it = bindings.jointPins.find(j.id);
    if (it == bindings.jointPins.end()) continue;
    float worst = 0.f;
    for (const sim::PinRef& pin : it->second) {
      const float limit = physics.pinLimit(pin);
      if (physics.pinBroken(pin) || limit <= 0.f) continue;
      worst = std::max(worst, physics.pinForce(pin) / limit);
    }
    map.joints[j.id] = worst;
    for (int partId : j.parts) {
      float& part = map.parts[partId];
      part = std::max(part, worst);
    }
  }
  return map;
}

}  // namespace game

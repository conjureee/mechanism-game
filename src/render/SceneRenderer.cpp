// Rysowanie sceny poziomu: teren, płytka, przewody, części, efekty.

#include "render/SceneRenderer.h"
#include "render/SceneCommon.h"

#include <algorithm>

#include "core/EnergyStyle.h"
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <vector>

#include "core/Units.h"
#include "game/Board.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"

namespace render {

using namespace scene;

namespace {

float axleAngle(const game::PlacedPart& p, const SceneView& v) {
  if (v.sim == nullptr) return 0.f;
  const auto it = v.bindings->axles.find(p.id);
  return it == v.bindings->axles.end() ? 0.f : v.sim->physics().axleAngle(it->second);
}

void drawWire(Renderer2D& r, const game::WireDef& w, const SceneView& v) {
  // w biegu przewód jedzie z bryłami (wireWorldPath), w budowie leży po swojej łamanej
  const std::vector<Vec2> pts =
      sagPath(v.sim != nullptr ? game::wireWorldPath(w, *v.sim, *v.bindings, *v.level, *v.solution) : w.path, 8);
  // poza płytką przewód grubszy na obrazie (przekrój i opór bez zmian)
  const float width =
      (0.0035f + 0.0028f * static_cast<float>(std::sqrt(w.crossSectionMm2))) * (v.level->board ? 1.f : 1.4f);
  std::optional<sim::Readout> ro;
  if (v.sim != nullptr) {
    const auto it = v.bindings->wires.find(w.id);
    if (it != v.bindings->wires.end()) ro = v.sim->readout(it->second);
  }
  const auto polyline = [&](float lineWidth, Color color, Vec2 shift = {}) {
    for (size_t i = 1; i < pts.size(); ++i) r.line(pts[i - 1] + shift, pts[i] + shift, lineWidth, color);
  };
  if (ro && ro->broken) {  // przepalony: zwęglona izolacja
    polyline(width, kCharred);
    return;
  }
  const float heat = ro ? static_cast<float>((ro->temperatureK - kWireGlowStartK) / (kWireGlowFullK - kWireGlowStartK))
                        : 0.f;
  const Color insulation = mix(kInsulation, kInsulationHot, heat);
  polyline(width, insulation);
  polyline(width * 0.3f, mix(insulation, kSign, 0.35f), {0.f, width * 0.2f});  // połysk izolacji
  if (ro && v.sim != nullptr) {  // kropki płynącego prądu
    for (Vec2 d : flowDots(pts, v.sim->time(), ro->current)) r.circle(d, width * 0.32f, kCurrent);
  }
}

// Płytka PCB: laminat, siatka otworów z polami lutowniczymi i ścieżki miedziane. Ścieżka czerwienieje jak przewód
// i po przepaleniu ma przerwę w środku.
void drawBoard(Renderer2D& r, const SceneView& v) {  // laminat i otwory, pod częściami
  const game::Level& level = *v.level;
  const game::Board& board = *level.board;
  const float pitch = game::holePitch(level);
  const Vec2 half{0.5f * static_cast<float>(board.w) * pitch, 0.5f * static_cast<float>(board.h) * pitch};
  r.box(level.bounds.center, half, 0.f, kBoardEdge, 0.6f * pitch);
  r.box(level.bounds.center, half - Vec2{0.25f * pitch, 0.25f * pitch}, 0.f, kBoardLaminate, 0.5f * pitch);
  for (int x = 0; x < board.w; ++x) {
    for (int y = 0; y < board.h; ++y) {
      const Vec2 at = game::holeWorldPos(level, {x, y});
      r.circle(at, 0.36f * pitch, kPad);
      r.circle(at, 0.16f * pitch, kHole);
    }
  }
}

// Ścieżki miedziane od spodu płytki. Z góry (alpha < 1) prześwitują przez laminat pod częściami; od spodu są pełne.
void drawTraces(Renderer2D& r, const SceneView& v, float alpha) {
  const auto fade = [alpha](Color c) { return withAlpha(c, alpha * static_cast<float>(c.a) / 255.f); };
  const game::Level& level = *v.level;
  const game::Board& board = *level.board;
  const float pitch = game::holePitch(level);
  if (v.solution == nullptr) return;
  const float scale = static_cast<float>(pitch / board.pitchM);  // milimetry płytki -> metry świata
  for (const game::Trace* trace : game::allTraces(level, *v.solution)) {
    const game::Trace& t = *trace;
    if (t.cells.size() < 2) continue;
    std::optional<sim::Readout> ro;
    if (v.sim != nullptr && v.bindings != nullptr) {
      const auto it = v.bindings->traces.find(t.id);
      if (it != v.bindings->traces.end()) ro = v.sim->readout(it->second);
    }
    const float width = static_cast<float>(t.widthMm * 1e-3) * scale;
    std::vector<Vec2> pts;
    for (const game::Hole& h : t.cells) pts.push_back(game::holeWorldPos(level, h));
    const float heat = ro ? std::clamp(static_cast<float>((ro->temperatureK - kWireGlowStartK) /
                                                          (kWireGlowFullK - kWireGlowStartK)), 0.f, 1.f)
                          : 0.f;
    const Color copper = fade(ro && ro->broken ? kCharred : mix(kCopperTrace, kInsulationHot, heat));
    for (size_t i = 1; i < pts.size(); ++i) r.line(pts[i - 1], pts[i], width, copper);
    for (const Vec2 end : {pts.front(), pts.back()}) {  // pola lutownicze na końcach
      r.circle(end, std::max(0.42f * pitch, width * 0.8f), copper);
      r.circle(end, 0.16f * pitch, kHole);
    }
    if (ro && ro->broken) {  // przepalona: przerwa w połowie ścieżki
      const size_t mid = pts.size() / 2;
      r.circle((pts[mid - 1] + pts[mid]) * 0.5f, width * 1.4f, kBoardLaminate);
    }
    if (ro && !ro->broken && v.sim != nullptr) {  // kropki płynącego prądu
      for (Vec2 d : flowDots(pts, v.sim->time(), ro->current)) r.circle(d, width * 0.32f, fade(kCurrent));
    }
  }
}

// Płytka od spodu: kropla lutu w otworze każdej nóżki (także niepodłączonej), nad ścieżkami, bo nóżka jest w nie
// wlutowana.
void drawBoardLegs(Renderer2D& r, const SceneView& v) {
  if (v.solution == nullptr) return;
  const float pitch = game::holePitch(*v.level);
  for (const game::PlacedPart* p : game::allParts(*v.level, *v.solution)) {
    for (const game::PinHole& pin : game::pinHoles(*v.level, *p)) {
      if (!pin.hole) continue;
      // nóżka wyraźna, ciemna obwódka, jasny lut, stalowy koniec drutu w środku
      const Vec2 at = game::holeWorldPos(*v.level, *pin.hole);
      r.circle(at, 0.5f * pitch, kOutlineDark);
      r.circle(at, 0.4f * pitch, kSolder);
      r.circle(at, 0.16f * pitch, kSteelDark);
    }
  }
}

// Miejsce złącza na ekranie: jedzie z pierwszą częścią, która ma ruch (bryła, oś, ciało); bez symulacji leży w `pos`.
Vec2 jointAt(const SceneView& v, const game::Joint& j) {
  if (v.sim == nullptr) return j.pos;
  for (int id : j.parts) {
    for (const game::PlacedPart* p : game::allParts(*v.level, *v.solution)) {
      if (p->id != id) continue;
      const Pose pose = poseOf(&v, *p);
      return pose.pos + (j.pos - p->pos).rotated(pose.turn);
    }
  }
  return j.pos;
}

// Śruba: sześciokątny łeb z nacięciem. Sworzeń: kółko z czopem; pęknięty sworzeń znika (jego zawias już nie trzyma).
void drawJoint(Renderer2D& r, const SceneView& v, const game::Joint& j, std::optional<Color> tint = std::nullopt) {
  const Paint paint{r, tint};
  const auto bolt = [&](Vec2 c) {
    hexagon(r, c, 0.0125f, 0.f, paint(kSteelDark));
    hexagon(r, c, 0.0095f, 0.f, paint(kSteel));
    r.box(c, {0.0055f, 0.0013f}, 0.6f, paint(kPin));
  };
  const auto pin = [&](Vec2 c, float stress = 0.f) {
    if (stress > 0.02f && !tint) {  // pierścień naprężenia: ciemny obrys odcina go od tła, jasny kolor od sworznia
      r.circle(c, 0.0215f, kPin);
      r.circle(c, 0.0185f, stressColor(stress));
    }
    r.circle(c, 0.0105f, paint(kSteelDark));
    r.circle(c, 0.0075f, paint(kSteel));
    r.circle(c, 0.0028f, paint(kPin));
  };
  if (j.kind == game::JointKind::Bolt) {
    bolt(jointAt(v, j));
    return;
  }
  if (v.sim == nullptr) {
    pin(j.pos);
    return;
  }
  const auto it = v.bindings->jointPins.find(j.id);
  if (it == v.bindings->jointPins.end() || it->second.empty()) {
    pin(jointAt(v, j));
    return;
  }
  const sim::PhysicsWorld& physics = v.sim->physics();
  for (const sim::PinRef& ref : it->second) {
    if (physics.pinBroken(ref)) continue;
    const float limit = physics.pinLimit(ref);
    pin(physics.pinPoint(ref), limit > 0.f ? physics.pinForce(ref) / limit : 0.f);
  }
}

// Długość strzałki rośnie z logarytmem siły (od 1 N do kilku kN mieści się w kilkunastu centymetrach).
float forceArrowLength(float newtons) { return 0.05f * std::log10(1.f + newtons / 10.f) + 0.012f; }

// Strzałki sił w sworzniach: kierunek siły więzi, długość w skali logarytmicznej; wartość w podpowiedzi przy kursorze.
void drawForceArrows(Renderer2D& r, const std::vector<game::ForceArrow>& arrows) {
  const float width = 2.5f / r.pixelsPerMeter();
  for (const game::ForceArrow& a : arrows) {
    const float length = forceArrowLength(a.newtons);
    const Vec2 tip = a.at + a.dir * length;
    const Vec2 side{-a.dir.y, a.dir.x};
    const float head = std::min(0.025f, length * 0.4f);
    r.line(a.at, tip, width, kForceArrow);
    r.line(tip, tip - a.dir * head + side * (head * 0.5f), width, kForceArrow);
    r.line(tip, tip - a.dir * head - side * (head * 0.5f), width, kForceArrow);
  }
}

// Moment silnika: łuk wokół osi (ok. 240°) ze strzałką na końcu; kierunek wg znaku, promień rośnie z logarytmem momentu.
void drawTorqueArrows(Renderer2D& r, const std::vector<game::TorqueArrow>& arrows) {
  const float width = 2.5f / r.pixelsPerMeter();
  constexpr int kSegments = 24;
  constexpr float kSweep = 4.2f;  // rad
  for (const game::TorqueArrow& a : arrows) {
    const float sign = a.newtonMeters > 0.0 ? 1.f : -1.f;
    const float radius = torqueArrowRadius(a.newtonMeters);
    const auto at = [&](float k) {
      const float th = static_cast<float>(kPi) * 0.5f + sign * kSweep * k;
      return a.at + Vec2{std::cos(th), std::sin(th)} * radius;
    };
    for (int i = 0; i < kSegments; ++i) r.line(at(static_cast<float>(i) / kSegments), at(static_cast<float>(i + 1) / kSegments), width, kForceArrow);
    const float th = static_cast<float>(kPi) * 0.5f + sign * kSweep;
    const Vec2 tip = at(1.f), tangent = Vec2{-std::sin(th), std::cos(th)} * sign, side{-tangent.y, tangent.x};
    const float head = 0.025f;
    r.line(tip, tip - tangent * head + side * (head * 0.5f), width, kForceArrow);
    r.line(tip, tip - tangent * head - side * (head * 0.5f), width, kForceArrow);
  }
}

void drawGoal(Renderer2D& r, const game::Zone& zone, bool lit, float pixel) {
  r.box(zone.center, zone.half, 0.f, kGoal);
  outline(r, zone.center, zone.half, 2.f * pixel, kGoalEdge);
  if (lit) {
    r.box(zone.center, zone.half, 0.f, kGoalGlow);
  }
}

}  // namespace

void drawBackdrop(Renderer2D& r, const Camera2D& camera, Color color) {
  r.box(camera.mirror(camera.center), camera.viewportPx * (0.5f / camera.pixelsPerMeter), 0.f, color);
}

void drawMenuBackdrop(Renderer2D& r, const Camera2D& camera, double timeS) {
  constexpr Color kFacetLeft{24, 28, 35};
  constexpr Color kFacetRight{18, 44, 50};
  const Vec2 half = camera.viewportPx * (0.5f / camera.pixelsPerMeter);
  const Vec2 lo = camera.center - half - Vec2{0.05f, 0.05f}, hi = camera.center + half + Vec2{0.05f, 0.05f};
  for (const Facet& f : lowPolyField(lo, hi, 0.2f, 11, timeS)) {
    const Vec2 c = (f.a + f.b + f.c) * (1.f / 3.f);
    const float across = 0.75f * (c.x - lo.x) / (hi.x - lo.x) + 0.25f * (c.y - lo.y) / (hi.y - lo.y);
    Color color = mix(kFacetLeft, kFacetRight, across);
    const float k = 1.f + 0.18f * f.shade;  // faseta zwrócona do światła jaśniejsza
    const auto lit = [k](uint8_t v) { return static_cast<uint8_t>(std::clamp(v * k, 0.f, 255.f)); };
    color = {lit(color.r), lit(color.g), lit(color.b)};
    r.triangle(f.a, f.b, f.c, color);
  }
}

void drawScene(Renderer2D& r, const SceneView& v) {
  const game::Level& level = *v.level;
  const auto drawTerrain = [&] {
    for (size_t i = 0; i < level.terrain.size(); ++i) {
      const game::TerrainBox& t = level.terrain[i];
      r.box(t.center, t.half, static_cast<float>(t.angleDeg * kPi / 180.0), terrainColor(t.material));
    }
  };
  drawTerrain();
  if (level.board) {
    drawBoard(r, v);
    if (!v.boardBottom) drawTraces(r, v, 0.45f);  // z góry: ścieżki prześwitują przez laminat, pod częściami
  }
  if (level.goal.bodyPartId != 0) drawGoal(r, level.goal.zone, v.goalLit, 1.f / r.pixelsPerMeter());
  for (const game::LightGoal& g : level.goal.lights) {  // światło do zapalenia: zielony pierścień
    const auto part = std::find_if(level.fixedParts.begin(), level.fixedParts.end(),
                                   [&](const game::PlacedPart& p) { return p.id == g.partId; });
    if (part == level.fixedParts.end()) continue;
    const auto ro = readoutOf(&v, g.partId);
    const bool met = ro && ro->light >= g.minLight;
    const Vec2 lightAt = poseOf(&v, *part).pos;
    // płytka: pierścień o promieniu trzech oczek, poza płytką 7,5 cm
    const float ringR = level.board ? 3.f * game::holePitch(level) : 0.075f;
    r.ring(lightAt, ringR, 2.5f / r.pixelsPerMeter(), met ? kGoalEdge : withAlpha(kGoalEdge, 0.45f));
    if (met) {
      r.ring(lightAt, ringR + (level.board ? 0.5f * game::holePitch(level) : 0.005f),
             level.board ? 0.8f * game::holePitch(level) : 0.012f, kGoalGlow);
    }
  }

  std::vector<const game::PlacedPart*> parts;
  for (const game::PlacedPart& p : level.fixedParts) parts.push_back(&p);
  if (v.solution != nullptr) {
    for (const game::PlacedPart& p : v.solution->parts) parts.push_back(&p);
  }
  // kolejność warstw: obudowy silników, koła zębate i koła, na wierzchu czerpaki
  const auto layer = [](const game::PlacedPart* p) {
    const game::PartType* t = game::findPartType(p->type);
    if (t == nullptr) return 0;
    return t->kind == game::PartKind::Motor ? 0 : t->kind == game::PartKind::BucketWheel ? 2 : 1;
  };
  // na wspólnej osi mniejsze koło musi być widać na tle większego (rozmiar z suwaka, nie z typu)
  const auto radius = [](const game::PlacedPart* p) {
    const game::PartType* t = game::findPartType(p->type);
    return t == nullptr ? 0.f : game::footprintHalf(*t, *p).x;
  };
  std::stable_sort(parts.begin(), parts.end(), [&](auto* a, auto* b) {
    return layer(a) != layer(b) ? layer(a) < layer(b) : radius(a) > radius(b);
  });
  const std::map<int, float> phases = gearPhases(parts);  // faza zębów z układu budowy: zazębienie się nie zmienia

  std::optional<game::StressMap> stressStorage;
  if (v.sim != nullptr && v.solution != nullptr) stressStorage = game::stressMap(*v.sim, *v.bindings, level, *v.solution);
  const game::StressMap* stress = stressStorage ? &*stressStorage : nullptr;

  // warstwy części (0 tył … 2 przód), w warstwie najpierw części osiowe, potem reszta
  const auto drawParts = [&] {
    for (int plane = 0; plane <= 2; ++plane) {
      for (int pass = 0; pass < 2; ++pass) {
        for (const game::PlacedPart* p : parts) {
          const game::PartType* t = game::findPartType(p->type);
          // na płytce część z obudową (np. silnik w puszce) rysuje się jak każda obudowa, nie jak bryła na osi
          const bool axle = t != nullptr && t->axleMounted && !(level.board && t->package);
          if (t == nullptr || std::clamp(p->layer, 0, 2) != plane || axle != (pass == 0)) continue;
          const auto ro = readoutOf(&v, p->id);
          // gorąca część czerwienieje, spalona jest czarna
          if (ro && ro->broken) r.setTint({18, 18, 18}, 0.85f);
          else r.setTint({232, 48, 28}, ro ? heatAmount(ro->temperatureK) : 0.f);
          if (pass == 0) {
            const auto phase = phases.find(p->id);
            const Pose pose = poseOf(&v, *p);
            // wał silnika kręci się osią, reszta osiowych tyle, ile oś albo bryła, na której siedzi
            const float spin = t->kind == game::PartKind::Motor ? axleAngle(*p, v) : pose.turn;
            drawAxlePart(r, *p, *t, pose, spin + (phase == phases.end() ? 0.f : phase->second), std::nullopt, &v);
          } else {
            drawPart(r, *p, *t, &v, std::nullopt, stress);
          }
          r.setTint({}, 0.f);
        }
      }
    }
    if (v.solution == nullptr) return;
    for (const game::Joint& j : game::allJoints(*v.level, *v.solution)) drawJoint(r, v, j);
  };
  drawParts();

  for (const game::PlacedPart* p : parts) {  // silniki nad kołami zębatymi: obrys, wał, zaciski
    const game::PartType* t = game::findPartType(p->type);
    if (t == nullptr || t->kind != game::PartKind::Motor || (level.board && t->package)) continue;
    drawMotorOverlay(r, *p, *t, poseOf(&v, *p), axleAngle(*p, v), motorColor(readoutOf(&v, p->id)), std::nullopt);
    const float turn = poseOf(&v, *p).turn;
    for (int i = 0; i < static_cast<int>(t->terminals.size()); ++i) {
      const Vec2 at = terminalAt(&v, *p, i);
      r.circle(at, 0.0115f, kOutlineDark);  // ciemna obwódka jak przy innych zaciskach
      r.circle(at, 0.009f, kTerminal);
      r.box(at, {0.0055f, 0.0012f}, 0.6f + turn, kPin);
    }
  }

  if (v.solution != nullptr) {
    for (const game::WireDef& w : v.solution->wires) drawWire(r, w, v);
  }
  if (level.board && v.boardBottom) {  // od spodu: ścieżki z prądem i luty na wierzchu
    drawTraces(r, v, 1.f);
    drawBoardLegs(r, v);
  }
  if (v.sim != nullptr) {  // najsłabszy sworzeń: zawsze w biegu (etykieta z procentem rysowana w interfejsie)
    if (const auto weak = game::weakestPin(*v.sim, *v.bindings)) {
      r.ring(weak->at, 0.036f, 0.0085f, kPin);
      r.ring(weak->at, 0.033f, 0.0055f, kForceArrow);
    }
  }
  if (v.showForces && v.sim != nullptr) {
    drawForceArrows(r, game::forceArrows(*v.sim, *v.bindings));
    if (v.solution != nullptr) drawTorqueArrows(r, game::torqueArrows(*v.sim, *v.bindings, level, *v.solution));
  }
  if (v.effects != nullptr) v.effects->draw(r);
}

void drawPartGhost(Renderer2D& r, const game::PlacedPart& p, Color tint, float angle, const game::Level* board) {
  const game::PartType* t = game::findPartType(p.type);
  if (t == nullptr) return;
  if (board != nullptr && board->board && t->package) {
    SceneView view;
    view.level = board;
    drawPackage(r, p, *t, *board, &view, tint, false);
    return;
  }
  if (t->axleMounted) {
    drawAxlePart(r, p, *t, {p.pos, 0.f}, angle, tint, nullptr);
    if (t->kind == game::PartKind::Motor) drawMotorOverlay(r, p, *t, {p.pos, 0.f}, angle, tint, tint);
  } else {
    drawPart(r, p, *t, nullptr, tint);
  }
}

// --- efekty ---

void Effects::draw(Renderer2D& r) const {
  for (const BurntMark& m : marks_) {  // czerwony „✕” z ciemną obwódką
    const float w = 0.28f * m.half;
    const Vec2 a{m.half, m.half}, b{m.half, -m.half};
    r.line(m.at - a, m.at + a, w * 1.6f, kBurntMarkEdge);
    r.line(m.at - b, m.at + b, w * 1.6f, kBurntMarkEdge);
    r.line(m.at - a, m.at + a, w, kBurntMark);
    r.line(m.at - b, m.at + b, w, kBurntMark);
  }
}

}  // namespace render

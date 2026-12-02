// Rysowanie pojedynczych części poza płytką.

#include "render/SceneCommon.h"

namespace render::scene {

namespace {

void strokeText(Renderer2D& r, Vec2 pos, Vec2 dir, float height, std::string_view text, Color color) {
  using Seg = std::array<float, 4>;
  const auto glyph = [](char ch) -> std::vector<Seg> {
    switch (ch) {
      case '0': return {{0, 0, 1, 0}, {1, 0, 1, 2}, {1, 2, 0, 2}, {0, 2, 0, 0}};
      case '1': return {{0.5f, 0, 0.5f, 2}, {0.5f, 2, 0.1f, 1.6f}};
      case '2': return {{0, 2, 1, 2}, {1, 2, 1, 1}, {1, 1, 0, 1}, {0, 1, 0, 0}, {0, 0, 1, 0}};
      case '3': return {{0, 2, 1, 2}, {1, 2, 1, 0}, {1, 0, 0, 0}, {0.2f, 1, 1, 1}};
      case '4': return {{0, 2, 0, 1}, {0, 1, 1, 1}, {1, 2, 1, 0}};
      case '5': return {{1, 2, 0, 2}, {0, 2, 0, 1}, {0, 1, 1, 1}, {1, 1, 1, 0}, {1, 0, 0, 0}};
      case '6': return {{1, 2, 0, 2}, {0, 2, 0, 0}, {0, 0, 1, 0}, {1, 0, 1, 1}, {1, 1, 0, 1}};
      case '7': return {{0, 2, 1, 2}, {1, 2, 0.3f, 0}};
      case '8': return {{0, 0, 1, 0}, {1, 0, 1, 2}, {1, 2, 0, 2}, {0, 2, 0, 0}, {0, 1, 1, 1}};
      case '9': return {{1, 1, 0, 1}, {0, 1, 0, 2}, {0, 2, 1, 2}, {1, 2, 1, 0}, {1, 0, 0, 0}};
      case ',': return {{0.4f, 0.1f, 0.2f, -0.4f}};
      case 'V': return {{0, 2, 0.5f, 0}, {0.5f, 0, 1, 2}};
      default: return {};
    }
  };
  const auto advance = [](char ch) { return ch == ',' ? 0.7f : ch == ' ' ? 0.6f : 1.5f; };
  float total = 0.f;
  for (char ch : text) total += advance(ch);
  const float unit = height / 2.f;
  const Vec2 up{-dir.y, dir.x};
  Vec2 origin = pos - dir * (0.5f * (total - 0.5f) * unit) - up * (height * 0.5f);
  for (char ch : text) {
    for (const Seg& sg : glyph(ch)) {
      r.line(origin + dir * (sg[0] * unit) + up * (sg[1] * unit), origin + dir * (sg[2] * unit) + up * (sg[3] * unit),
             0.28f * unit, color);
    }
    origin += dir * (advance(ch) * unit);
  }
}

// Pogrubienie obrazu części poza płytką na czas rysowania jednej części (przywraca poprzednie).
struct InflateGuard {
  Renderer2D& r;
  float before;
  InflateGuard(Renderer2D& renderer, float k) : r(renderer), before(renderer.inflate()) { r.setInflate(k); }
  ~InflateGuard() { r.setInflate(before); }
};

}  // namespace

void drawPart(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, const SceneView* v,
              std::optional<Color> tint, const game::StressMap* stress) {
  const Paint paint{r, tint};
  const Vec2 half = game::footprintHalf(t, p);
  const Pose pose = poseOf(v, p);
  const Vec2 at = pose.pos;
  const float turn = pose.turn;
  // rqq: obrót samą ćwiartką (do połówek wymiarów, osiowo), rq: miejsce w świecie z obrotem bryły
  const auto rqq = [&](Vec2 local) { return game::rotateQuarter(local, p.rotationQuarter); };
  const auto rq = [&](Vec2 local) { return rqq(local).rotated(turn); };
  const auto absHalf = [&](Vec2 localHalf) {
    const Vec2 rh = rqq(localHalf);
    return Vec2{std::abs(rh.x), std::abs(rh.y)};
  };
  const game::Level* boardLevel = v != nullptr && v->level != nullptr && v->level->board ? v->level : nullptr;
  if (boardLevel != nullptr && t.package) {  // na płytce obudowa w prawdziwych wymiarach
    drawPackage(r, p, t, *boardLevel, v, tint, v->boardBottom);
    return;
  }
  // poza płytką części elektryczne rysują się większe (sam obraz; czujnik krańcówki zostaje w skali fizyki)
  const bool inflated = boardLevel == nullptr && drawsInflatedOffBoard(t);
  const InflateGuard inflateGuard{r, inflated ? kSpacePartScale : r.inflate()};
  const auto terminal = [&](int i) {
    if (boardLevel != nullptr) {  // płytka: zacisk to otwór, w którym nóżka jest wlutowana
      if (const auto hole = game::terminalHole(*boardLevel, p, i)) return game::holeWorldPos(*boardLevel, *hole);
    }
    return at + rq(t.terminals[static_cast<size_t>(i)].offset);
  };
  switch (t.kind) {
    case game::PartKind::Jumper: {  // zworka: goły drut nad płytką
      r.line(terminal(0), terminal(1), 0.0018f, paint(kSteel));
      break;
    }
    case game::PartKind::Beam: {
      const auto [a, b] = game::beamEnds(p);
      const Vec2 d = (b - a).rotated(turn);  // koniec belki w świecie względem początku
      const float length = d.length();
      const float angle = std::atan2(d.y, d.x);
      const float side = static_cast<float>(game::kBeamSide / 2.0);
      Color body = beamColor(t.material);
      if (stress != nullptr) {  // belka czerwienieje z obciążeniem najbardziej obciążonego sąsiedniego sworznia
        const auto it = stress->parts.find(p.id);
        if (it != stress->parts.end()) body = stressTint(body, it->second);
      }
      r.box(at + d * 0.5f, {length * 0.5f, side}, angle, paint(body), 0.004f);
      const Vec2 axis = d * (1.f / std::max(length, 1e-6f));
      const int holes = static_cast<int>(std::floor(length / kBeamHoleStep + 1e-3f)) + 1;
      for (int k = 0; k < holes; ++k) r.circle(at + axis * (k * kBeamHoleStep), kBeamHoleRadius, paint(kHole));
      break;
    }
    case game::PartKind::Battery: {
      if (t.id == "cell_aa") {  // leżący walec AA, czubek „+” po stronie zacisku +
        const Vec2 plusT = t.terminals[0].offset, minusT = t.terminals[1].offset;
        const float sx = plusT.x < minusT.x ? -1.f : 1.f;  // strona „+” wzdłuż osi x
        const float k = r.inflate();                       // pogrubienie obrazu: przesunięcia rosną razem z kształtami
        const float len = 0.037f * k, rad = 0.0135f;       // połowa długości (z pogrubieniem) i promień walca
        const auto qb = [&](Vec2 local, Vec2 localHalf, Color c, float corner) {
          r.box(at + rq(local), absHalf(localHalf), turn, paint(c), corner);
        };
        const auto ql = [&](Vec2 a, Vec2 b, float w, Color c) { r.line(at + rq(a), at + rq(b), w, paint(c)); };
        ql({sx * len * 0.8f, 0.f}, plusT, 0.003f, kSteel);  // blaszki do zacisków
        ql({-sx * len, 0.f}, minusT, 0.003f, kSteel);
        qb({sx * (len + 0.004f * k), 0.f}, {0.004f, 0.0055f}, kSteel, 0.0015f);  // czubek „+”
        qb({-sx * (len + 0.001f * k), 0.f}, {0.0016f, rad * 0.9f}, kSteel, 0.001f);  // denko „−”
        qb({0.f, 0.f}, {len / k, rad}, kCellWrap, rad * 0.9f);                     // koszulka
        qb({sx * len * 0.8f, 0.f}, {len / k * 0.2f, rad}, kSteel, rad * 0.9f);  // stalowa czapka „+”
        if (!tint) {
          qb({-sx * len * 0.2f, rad * 0.6f * k}, {len / k * 0.75f, rad * 0.14f}, kCellWrapLight, rad * 0.14f);
          qb({-sx * len * 0.2f, -rad * 0.72f * k}, {len / k * 0.75f, rad * 0.18f}, kCellWrapDark, rad * 0.18f);
          const Vec2 dir = rq({1.f, 0.f});
          strokeText(r, at + rq({-sx * 0.008f * k, 0.f}), dir.x < -0.5f || dir.y < -0.5f ? dir * -1.f : dir, 0.0105f, "1,5 V",
                     kCellPrint);
          const Vec2 sign = at + rq({sx * len * 0.8f, 0.f});
          r.line(sign - Vec2{0.0045f, 0.f}, sign + Vec2{0.0045f, 0.f}, 0.0018f, kPlus);  // „+” na czapce
          r.line(sign - Vec2{0.f, 0.0045f}, sign + Vec2{0.f, 0.0045f}, 0.0018f, kPlus);
        }
        break;
      }
      r.box(at, half, turn, paint(kBattery), 0.008f);
      const Vec2 h0 = t.footprintHalf;
      const auto quarterBox = [&](Vec2 local, Vec2 localHalf, Color c, float corner) {
        r.box(at + rq(local), absHalf(localHalf), turn, paint(c), corner);
      };
      quarterBox({0.f, -h0.y * 0.3f}, {h0.x * 0.9f, h0.y * 0.3f}, kBatteryBand, 0.004f);
      const Vec2 plus = t.terminals[0].offset, minus = t.terminals[1].offset;
      quarterBox(plus - Vec2{0.f, 0.006f}, {0.012f, 0.006f}, kPlus, 0.002f);
      quarterBox(minus - Vec2{0.f, 0.006f}, {0.012f, 0.006f}, kMinusCap, 0.002f);
      quarterBox(plus - Vec2{0.f, 0.028f}, {0.008f, 0.0018f}, kSign, 0.f);  // „+”
      quarterBox(plus - Vec2{0.f, 0.028f}, {0.0018f, 0.008f}, kSign, 0.f);
      quarterBox(minus - Vec2{0.f, 0.028f}, {0.008f, 0.0018f}, kSign, 0.f);  // „−”
      // w biegu: pasek zapasu energii nad częścią (poziomo, niezależnie od obrotu)
      if (const auto ro = readoutOf(v, p.id); ro && ro->hasEnergy && !tint) {
        const float frac = std::clamp(static_cast<float>(ro->energyLeftFraction), 0.f, 1.f);
        // płytka: pasek tuż nad korpusem w skali oczka; poza płytką jak dotąd
        const float halfW = boardLevel != nullptr ? half.x : std::max(half.x, 0.03f);
        const float barH = boardLevel != nullptr ? 0.3f * game::holePitch(*boardLevel) : 0.006f;
        const Vec2 mid = at + Vec2{0.f, boardLevel != nullptr ? half.y + game::holePitch(*boardLevel)
                                                               : std::max(half.x, half.y) + 0.022f};
        r.box(mid, {halfW + 0.0035f, barH + 0.0035f}, 0.f, energyColor(kEnergyRgbOutline), 0.004f);  // cienki obrys
        r.box(mid, {halfW + 0.0015f, barH + 0.0015f}, 0.f, energyColor(kEnergyRgbTrack), 0.003f);
        const Color fill = energyColor(energyRgb(energyLevel(ro->energyLeftFraction)));
        if (frac > 0.f) r.box(mid + Vec2{-halfW * (1.f - frac), 0.f}, {halfW * frac, barH}, 0.f, fill, 0.002f);
      }
      break;
    }
    case game::PartKind::Switch: {
      r.box(at, half, turn, paint(kSwitchBody), 0.006f);
      const Vec2 a = terminal(0), b = terminal(1);
      const auto ro = readoutOf(v, p.id);
      const bool closed = ro ? ro->closed : p.closed;
      const Vec2 tip = closed ? b : a + (b - a).rotated(0.5f) * 0.9f;
      r.line(a, tip, 0.005f, paint(kSteel));
      r.circle(a, 0.005f, paint(kSteelDark));
      break;
    }
    case game::PartKind::LimitSwitch: {
      const sim::LimitSwitchParams s = game::limitSwitchSensor(p);
      const Vec2 sensorAt = at + (s.center - p.pos).rotated(turn);  // czujnik jedzie z bryłą
      const auto ro = readoutOf(v, p.id);
      const bool triggered = ro && (ro->closed == s.normallyOpen);
      if (triggered && !tint) {
        r.box(sensorAt, s.halfExtents, turn, paint(kSensorGlow));
      } else {
        r.box(sensorAt, s.halfExtents, turn, paint(kSensorIdle));
      }
      r.box(at, half, turn, paint(kSwitchBody), 0.005f);
      const Vec2 h0 = t.footprintHalf;
      const Vec2 pivot = at + rq({-h0.x * 0.7f, h0.y});
      const Vec2 tip = at + rq({h0.x * 0.8f, h0.y + (triggered ? 0.004f : 0.012f)});
      r.line(pivot, tip, 0.003f, paint(kSteel));
      r.circle(tip, 0.0045f, paint(kSteel));
      const Color led = p.normallyOpen ? kNo : kNc;
      r.circle(at, 0.005f, paint(led));
      if (triggered && !tint) {
        r.circle(at, 0.008f, paint(withAlpha(led, 0.5f)));
      }
      break;
    }
    case game::PartKind::Resistor: {
      const Vec2 a = terminal(0), b = terminal(1);
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      r.line(a, b, 0.003f, paint(kSteel));  // wyprowadzenia
      const Vec2 axis = (b - a) * (1.f / std::max((b - a).length(), 1e-6f));
      r.line(at - axis * 0.024f, at + axis * 0.024f, 0.02f, paint(burnt ? kCharred : kResistorBody));
      if (burnt) break;
      const float angle = std::atan2(axis.y, axis.x);
      const auto bands = resistorBands(game::paramValue(t, p, "resistance"));
      const float offsets[] = {-0.014f, -0.006f, 0.002f, 0.014f};
      for (int i = 0; i < 4; ++i) {
        r.box(at + axis * offsets[i], {0.0025f, 0.0095f}, angle, paint(bands[static_cast<size_t>(i)]));
      }
      break;
    }
    case game::PartKind::Lamp: {
      const auto ro = readoutOf(v, p.id);
      const float light = ro ? static_cast<float>(ro->light) : 0.f;
      const bool burnt = ro && ro->broken;
      const Vec2 bulb = at + rq({0.f, 0.008f});
      r.line(terminal(0), at + rq({-0.008f, -0.03f}), 0.003f, paint(kSteel));
      r.line(terminal(1), at + rq({0.008f, -0.03f}), 0.003f, paint(kSteel));
      r.box(at + rq({0.f, -0.026f}), absHalf({0.013f, 0.011f}), turn, paint(kSteel), 0.003f);
      r.circle(bulb, 0.028f, paint(burnt ? Color{90, 90, 96, 140} : Color{214, 222, 230, 70}));
      r.ring(bulb, 0.028f, 0.002f, paint({220, 228, 236, 150}));
      const Color filament = mix({70, 70, 74}, {255, 236, 190}, std::min(light * 2.f, 1.f));
      if (burnt) {  // przepalone włókno: dwa kikuty
        r.line(bulb + rq({-0.009f, -0.004f}), bulb + rq({-0.003f, 0.002f}), 0.0018f, paint(filament));
        r.line(bulb + rq({0.009f, -0.004f}), bulb + rq({0.004f, 0.0f}), 0.0018f, paint(filament));
      } else {
        r.line(bulb + rq({-0.009f, -0.004f}), bulb + rq({0.009f, -0.004f}), 0.0018f, paint(filament));
      }
      if (light > 0.01f && !tint) {  // poświata rośnie z jasnością
        r.circle(bulb, 0.02f + 0.05f * std::sqrt(std::min(light, 2.f)), withAlpha(kLampGlow, std::min(light, 1.5f) * 0.5f));
        r.circle(bulb, 0.02f, withAlpha({255, 244, 214}, std::min(light, 1.f) * 0.8f));
      }
      break;
    }
    case game::PartKind::Led: {
      const auto ro = readoutOf(v, p.id);
      const float light = ro ? static_cast<float>(ro->light) : 0.f;
      const bool burnt = ro && ro->broken;
      r.line(terminal(0), at + rq({-0.005f, -0.006f}), 0.0025f, paint(kSteel));
      r.line(terminal(1), at + rq({0.005f, -0.006f}), 0.0025f, paint(kSteel));
      const Color body = burnt ? Color{70, 34, 32} : mix(kLedRed, kLedLit, std::min(light, 1.f));
      r.box(at + rq({0.f, -0.004f}), absHalf({0.012f, 0.003f}), turn, paint(body), 0.001f);
      r.circle(at + rq({0.f, 0.006f}), 0.011f, paint(body));
      if (light > 0.01f && !tint) {
        r.circle(at + rq({0.f, 0.006f}), 0.015f + 0.03f * std::sqrt(std::min(light, 2.f)),
                 withAlpha(kLedLit, std::min(light, 1.5f) * 0.45f));
      }
      break;
    }
    case game::PartKind::Diode: {  // obudowa osiowa jak rezystor; pasek przy katodzie (zacisk K)
      const Vec2 a = terminal(0), b = terminal(1);
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      const bool zener = t.diode.zenerVolts > 0.0;
      r.line(a, b, 0.0025f, paint(kSteel));  // wyprowadzenia
      const Vec2 axis = (b - a) * (1.f / std::max((b - a).length(), 1e-6f));
      r.line(at - axis * 0.016f, at + axis * 0.016f, 0.014f,
             paint(burnt ? kCharred : zener ? kZenerGlass : kDiodeBody));
      if (burnt) break;
      r.box(at + axis * 0.009f, {0.0025f, 0.0068f}, std::atan2(axis.y, axis.x),
            paint(zener ? kDiodeBody : kDiodeBand));
      break;
    }
    case game::PartKind::Bjt: {  // TO-92: półwalec z płaską stroną z przodu, nóżki C, B, E w dół
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      for (int i = 0; i < 3; ++i) {
        r.line(terminal(i), at + rq({(i - 1) * 0.006f, -0.01f}), 0.002f, paint(kSteel));
      }
      r.box(at + rq({0.f, 0.003f}), absHalf({0.012f, 0.013f}), turn, paint(burnt ? kCharred : kDiodeBody),
            0.007f);
      if (burnt) break;
      r.box(at + rq({0.f, -0.004f}), absHalf({0.008f, 0.0015f}), turn, paint(t.bjt.pnp ? kPMark : kNMark));
      break;
    }
    case game::PartKind::Mosfet: {  // TO-220: metalowa wypustka z otworem u góry, nóżki G, D, S w dół
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      for (int i = 0; i < 3; ++i) {
        r.line(terminal(i), at + rq({(i - 1) * 0.008f, -0.018f}), 0.0025f, paint(kSteel));
      }
      r.box(at + rq({0.f, 0.022f}), absHalf({0.018f, 0.011f}), turn, paint(kSteel), 0.002f);
      r.box(at + rq({0.f, -0.004f}), absHalf({0.018f, 0.015f}), turn, paint(burnt ? kCharred : kDiodeBody),
            0.002f);
      r.circle(at + rq({0.f, 0.024f}), 0.004f, paint(kHole));
      if (burnt) break;
      r.box(at + rq({0.f, -0.004f}), absHalf({0.012f, 0.0015f}), turn,
            paint(t.mosfet.pChannel ? kPMark : kNMark));
      break;
    }
    case game::PartKind::OpAmp: {  // DIP-8: czarna obudowa z wycięciem po lewej, pięć nóżek w dół
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      for (int i = 0; i < 5; ++i) {
        const Vec2 leg = t.terminals[static_cast<size_t>(i)].offset;
        r.line(terminal(i), at + rq({leg.x, -0.008f}), 0.002f, paint(kSteel));
      }
      r.box(at + rq({0.f, 0.002f}), absHalf({0.029f, 0.012f}), turn, paint(burnt ? kCharred : kDiodeBody),
            0.002f);
      r.circle(at + rq({-0.029f, 0.002f}), 0.004f, paint(kHole));
      if (burnt) break;
      r.box(at + rq({0.003f, 0.002f}), absHalf({0.018f, 0.0015f}), turn,
            paint(t.opamp.comparatorHysteresisV > 0.0 ? kComparatorMark : kNMark));
      break;
    }
    case game::PartKind::Regulator: {  // TO-220 jak MOSFET, nóżki IN, GND, OUT, złoty nadruk
      for (int i = 0; i < 3; ++i) {
        r.line(terminal(i), at + rq({(i - 1) * 0.008f, -0.018f}), 0.0025f, paint(kSteel));
      }
      r.box(at + rq({0.f, 0.022f}), absHalf({0.018f, 0.011f}), turn, paint(kSteel), 0.002f);
      r.box(at + rq({0.f, -0.004f}), absHalf({0.018f, 0.015f}), turn, paint(kDiodeBody), 0.002f);
      r.circle(at + rq({0.f, 0.024f}), 0.004f, paint(kHole));
      r.box(at + rq({0.f, -0.004f}), absHalf({0.012f, 0.0015f}), turn, paint(kRegulatorMark));
      break;
    }
    case game::PartKind::Capacitor: {
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      r.line(terminal(0), at + rq({-0.012f, -0.02f}), 0.0025f, paint(kSteel));
      r.line(terminal(1), at + rq({0.012f, -0.02f}), 0.0025f, paint(kSteel));
      r.box(at + rq({0.f, 0.006f}), absHalf({0.018f, 0.026f}), turn,
            paint(burnt ? kCharred : kCapacitorBody), 0.004f);
      if (burnt) break;
      r.box(at + rq({0.011f, 0.006f}), absHalf({0.004f, 0.024f}), turn, paint({180, 186, 194}));  // pasek „−”
      if (ro) {  // naładowanie: pasek rośnie z U/U_max
        const float charge = std::clamp(static_cast<float>(ro->voltage / 16.0), 0.f, 1.f);
        r.box(at + rq({-0.008f, -0.016f + 0.022f * charge}), absHalf({0.003f, 0.022f * charge}), turn,
              paint(kBatteryBand));
      }
      break;
    }
    case game::PartKind::Inductor: {  // karkas z miedzianymi zwojami
      if (t.id == "emp_coil") {  // duża cewka impulsowa widziana z boku, oś poziomo
        const float h = static_cast<float>(paramValue(t, p, "radius_cm") * 0.01);
        r.line(terminal(0), at + rq({-0.02f, -h}), 0.0025f, paint(kSteel));
        r.line(terminal(1), at + rq({0.02f, -h}), 0.0025f, paint(kSteel));
        r.box(at, absHalf({0.03f, h}), turn, paint(kCopperCoil), 0.004f);
        for (int i = -4; i <= 4; ++i) {
          r.line(at + rq({i * 0.006f, -h}), at + rq({i * 0.006f, h}), 0.0012f, paint(mix(kCopperCoil, kHole, 0.4f)));
        }
        break;
      }
      r.line(terminal(0), terminal(1), 0.0025f, paint(kSteel));
      r.box(at, absHalf({0.022f, 0.016f}), turn, paint(kCopperCoil), 0.003f);
      for (int i = -3; i <= 3; ++i) {
        r.line(at + rq({i * 0.006f, -0.016f}), at + rq({i * 0.006f, 0.016f}), 0.0012f, paint(mix(kCopperCoil, kHole, 0.4f)));
      }
      break;
    }
    case game::PartKind::Transformer: {  // rdzeń EI z blach i dwa uzwojenia: pierwotne z lewej, wtórne z prawej
      for (int i = 0; i < 4; ++i) {
        r.line(terminal(i), at + rq({(i < 2 ? -0.018f : 0.018f), -0.018f}), 0.0025f, paint(kSteel));
      }
      r.box(at, absHalf({0.032f, 0.026f}), turn, paint(kSteelDark), 0.003f);  // rama rdzenia
      r.box(at + rq({-0.015f, 0.f}), absHalf({0.011f, 0.019f}), turn, paint(kCopperCoil), 0.003f);
      r.box(at + rq({0.015f, 0.f}), absHalf({0.011f, 0.019f}), turn, paint(kCopperCoil), 0.003f);
      r.box(at, absHalf({0.004f, 0.026f}), turn, paint(kSteel));  // środkowa kolumna
      for (int i = -3; i <= 3; ++i) {  // zwoje
        for (const float x : {-0.015f, 0.015f}) {
          r.line(at + rq({x - 0.01f, i * 0.005f}), at + rq({x + 0.01f, i * 0.005f}), 0.0008f,
                 paint(mix(kCopperCoil, kHole, 0.4f)));
        }
      }
      break;
    }
    case game::PartKind::Fuse: {  // szklana rurka, drucik znika po przepaleniu
      const auto ro = readoutOf(v, p.id);
      const bool blown = ro && ro->broken;
      r.box(at, absHalf({0.022f, 0.006f}), turn, paint({200, 220, 230}), 0.003f);
      r.box(at + rq({-0.025f, 0.f}), absHalf({0.005f, 0.007f}), turn, paint(kSteel));
      r.box(at + rq({0.025f, 0.f}), absHalf({0.005f, 0.007f}), turn, paint(kSteel));
      if (!blown) r.line(at + rq({-0.02f, 0.f}), at + rq({0.02f, 0.f}), 0.001f, paint(kSteelDark));
      else r.box(at, absHalf({0.008f, 0.004f}), turn, paint(kCharred));
      break;
    }
    case game::PartKind::PushButton: {  // podstawa i grzybek, wciśnięty opada
      const auto ro = readoutOf(v, p.id);
      const bool pressed = ro && ro->closed;
      r.box(at + rq({0.f, -0.005f}), absHalf({0.02f, 0.008f}), turn, paint(kSwitchBody), 0.003f);
      r.box(at + rq({0.f, pressed ? 0.004f : 0.009f}), absHalf({0.009f, 0.004f}), turn, paint({200, 60, 50}),
            0.003f);
      break;
    }
    case game::PartKind::Bridge: {  // czarna kostka, cztery nóżki
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      for (int i = 0; i < 4; ++i) {
        r.line(terminal(i), at + rq({(i - 1.5f) * 0.02f, -0.015f}), 0.0025f, paint(kSteel));
      }
      r.box(at + rq({0.f, 0.004f}), absHalf({0.036f, 0.022f}), turn, paint(kSteelDark), 0.004f);
      r.box(at + rq({0.f, 0.004f}), absHalf({0.034f, 0.02f}), turn, paint(burnt ? kCharred : kDiodeBody),
            0.003f);
      if (burnt) break;
      // nadruk ~ + − ~ nad nóżkami, żeby czarna kostka nie znikała na ciemnym tle
      for (int i = 0; i < 4; ++i) {
        const Vec2 m = at + rq({(i - 1.5f) * 0.02f, 0.012f});
        const Color c = i == 1 ? Color{220, 60, 50} : Color{205, 210, 218};
        if (i == 0 || i == 3) {  // „~”: trzy odcinki łamanej, jak na obudowie płytkowej
          const Vec2 a = m + rq({-0.004f, -0.0008f}) - rq({0.f, 0.f}), b = m + rq({-0.0013f, 0.0016f}) - rq({0.f, 0.f});
          const Vec2 d = m + rq({0.0013f, -0.0016f}) - rq({0.f, 0.f}), e = m + rq({0.004f, 0.0008f}) - rq({0.f, 0.f});
          r.line(a, b, 0.0012f, paint(c));
          r.line(b, d, 0.0012f, paint(c));
          r.line(d, e, 0.0012f, paint(c));
          continue;
        }
        r.box(m, absHalf({0.004f, 0.0012f}), turn, paint(c));
        if (i == 1) r.box(m, absHalf({0.0012f, 0.004f}), turn, paint(c));
      }
      break;
    }
    case game::PartKind::WeldContact: {  // lewy kawałek stoi, prawy dojeżdża; styk żarzy się z temperaturą
      const auto ro = readoutOf(v, p.id);
      const float gap = ro ? static_cast<float>(ro->gapM) : static_cast<float>(paramValue(t, p, "gap"));
      const float tempC = ro ? static_cast<float>(ro->temperatureK - 273.15) : 20.f;
      const game::WeldPieceBoxes pieces = game::weldPieceBoxes(gap);  // stykają się czołami, nie nachodzą
      r.box(at + rq(pieces.fixedCenter), absHalf(pieces.half), turn, paint(kSteel), 0.002f);
      r.box(at + rq(pieces.movingCenter), absHalf(pieces.half), turn, paint(kSteel), 0.002f);
      r.box(at + rq({-0.09f, -0.018f}), absHalf({0.008f, 0.008f}), turn, paint(kSteelDark));  // uchwyt A
      r.box(at + rq({0.09f, -0.018f}), absHalf({0.008f, 0.008f}), turn, paint(kSteelDark));   // uchwyt B
      r.line(terminal(1), at + rq({0.09f + gap, -0.01f}), 0.002f, paint(kCopperCoil));  // giętki przewód
      if (ro && ro->welded) {  // spoina: ciemniejszy wałek na złączu
        r.box(at, absHalf({0.004f, 0.014f}), turn, paint(mix(kSteelDark, Color{90, 70, 60}, 0.5f)), 0.003f);
      }
      if (tempC > 500.f) {  // żar: od czerwieni przez pomarańcz do białego
        const float k = std::clamp((tempC - 500.f) / 1500.f, 0.f, 1.f);
        const Color glow = mix(Color{200, 40, 20}, Color{255, 240, 200}, k);
        r.circle(at, 0.004f + 0.01f * k, paint(glow));
      }
      break;
    }
    case game::PartKind::Radio: {  // pętla odbiorcza widziana z boku (w osi cewki), skrzynka pod nią
      const auto ro = readoutOf(v, p.id);
      const bool burnt = ro && ro->broken;
      const Vec2 c = at + Vec2{static_cast<float>(paramValue(t, p, "shift")), 0.f};
      const float loop = static_cast<float>(paramValue(t, p, "radius_cm") * 0.01);
      const auto copper = paint(burnt ? kCharred : kCopperCoil);
      // pętla z boku: wąska elipsa (krawędź zwojów) prostopadła do osi cewki
      for (int i = 0; i < 32; ++i) {
        const float a0 = static_cast<float>(i * 2.0 * kPi / 32), a1 = static_cast<float>((i + 1) * 2.0 * kPi / 32);
        r.line(c + rq({0.006f * std::cos(a0), loop * std::sin(a0)}), c + rq({0.006f * std::cos(a1), loop * std::sin(a1)}),
               0.003f, copper);
      }
      const Vec2 box = c + rq({0.f, -loop - 0.03f});
      r.box(box, absHalf({0.045f, 0.028f}), turn, paint(burnt ? kCharred : kRelayCase), 0.006f);
      r.circle(box + rq({-0.02f, 0.f}), 0.014f, paint(burnt ? kCharred : kSteelDark));  // głośnik
      r.box(box + rq({0.02f, 0.008f}), absHalf({0.016f, 0.008f}), turn,
            paint(burnt ? kCharred : Color{230, 200, 120}));  // skala
      if (burnt) r.circle(box + rq({0.03f, 0.045f}), 0.014f, paint(Color{70, 70, 70}));  // dym
      break;
    }
    case game::PartKind::DcSupply: {  // zasilacz 12 V DC: czarna kostka wtyczkowa, dwie szyny i znak „=”
      const auto ro = readoutOf(v, p.id);
      const bool tripped = ro && ro->broken;  // zabezpieczenie zadziałało
      r.box(at, half, turn, paint(kPackageBlack), 0.006f);  // wyłączony to nie spalony
      for (float dy : {0.006f, -0.006f}) {
        r.line(at + rq({-0.02f, dy}), at + rq({0.02f, dy}), 0.0035f, paint(kRegulatorMark));
      }
      r.circle(at + rq({0.024f, 0.022f}), 0.004f, paint(tripped ? kPlus : kNo));  // kontrolka
      break;
    }
    case game::PartKind::AcSource: {  // obudowa zasilacza z sinusoidą; transformator 9 V ma rdzeń i dwa uzwojenia
      if (t.id == "transformer_9v_ac") {
        const auto ro = readoutOf(v, p.id);
        const bool burnt = ro && ro->broken;
        r.box(at, half, turn, paint(burnt ? kCharred : kRelayCase), 0.006f);
        r.box(at, absHalf({0.026f, 0.004f}), turn, paint(kSteel), 0.001f);  // rdzeń
        for (float x : {-0.014f, 0.014f}) {
          r.box(at + rq({x, 0.f}), absHalf({0.007f, 0.016f}), turn, paint(burnt ? kCharred : kCopperCoil),
                0.003f);  // uzwojenia
        }
        break;
      }
      r.box(at, half, turn, paint(kRelayCase), 0.006f);
      for (int i = 0; i < 10; ++i) {
        const float x0 = -0.022f + 0.0044f * i, x1 = x0 + 0.0044f;
        r.line(at + rq({x0, 0.008f * std::sin(x0 * 285.f)}), at + rq({x1, 0.008f * std::sin(x1 * 285.f)}), 0.0015f,
               paint(kRegulatorMark));
      }
      break;
    }
    case game::PartKind::Relay: {
      const auto ro = readoutOf(v, p.id);
      const bool energized = ro && ro->closed;
      if (t.terminals.size() == 4) {  // stycznik: walec elektromagnesu, dwie grube śruby styku, kontrolka
        const bool burnt = ro && ro->broken;
        r.box(at, half, turn, paint(burnt ? kCharred : kRelayCase), 0.012f);
        r.box(at + rq({-0.012f, 0.008f}), absHalf({0.02f, 0.018f}), turn, paint(kCopperCoil), 0.004f);
        r.circle(at + rq({0.022f, 0.016f}), 0.007f, paint(kSteel));
        r.circle(at + rq({0.022f, -0.006f}), 0.007f, paint(kSteel));
        r.line(at + rq({0.022f, 0.016f}), at + rq({0.022f, -0.006f}), energized ? 0.004f : 0.001f,
               paint(energized ? kCopperCoil : kSteelDark));  // mostek styku
        r.circle(at + rq({-0.03f, -0.022f}), 0.004f, paint(energized ? kNo : Color{50, 60, 54}));
        break;
      }
      r.box(at, half, turn, paint(kRelayCase), 0.006f);
      r.box(at + rq({-0.025f, 0.f}), absHalf({0.014f, 0.016f}), turn, paint(kCopperCoil), 0.003f);
      // kotwica: opada na cewkę po zadziałaniu i przerzuca styk z NC na NO
      const Vec2 pivot = at + rq({0.0f, 0.018f});
      const Vec2 tip = at + rq(energized ? Vec2{0.035f, 0.004f} : Vec2{0.035f, 0.016f});
      r.line(pivot, tip, 0.003f, paint(kSteel));
      r.circle(at + rq({0.035f, 0.0f}), 0.003f, paint(kTerminal));    // styk NO
      r.circle(at + rq({0.035f, 0.021f}), 0.003f, paint(kTerminal));  // styk NC
      r.circle(at + rq({0.04f, -0.018f}), 0.004f, paint(energized ? kNo : Color{50, 60, 54}));
      break;
    }
    case game::PartKind::Weight: {  // pose: ciało swobodne albo bryła maszyny
      r.box(at, half, turn, paint(kWeightSteel), std::min(half.x, half.y) * 0.18f);
      // uchwyt i wybite pole na oznaczenie masy
      r.ring(at + Vec2{0.f, half.y * 0.98f}.rotated(turn), half.x * 0.32f, half.x * 0.09f, paint(kSteelDark));
      r.box(at + Vec2{0.f, -half.y * 0.15f}.rotated(turn), half * 0.55f, turn, paint(mix(kWeightSteel, kPin, 0.35f)),
            half.x * 0.08f);
      break;
    }
    case game::PartKind::Spring:
    case game::PartKind::Piston: {
      const game::SliderGeometry g = game::sliderGeometry(p);
      Vec2 plate = g.slider.start;
      if (v != nullptr && v->sim != nullptr) {
        const auto it = v->bindings->sliders.find(p.id);
        if (it != v->bindings->sliders.end()) plate = v->sim->physics().bodyPosition(v->sim->physics().sliderBody(it->second));
      }
      // podstawa i prowadnica jadą z bryłą, do której są przykręcone (turn); osie w układzie świata
      const Vec2 baseCenter = at + (g.baseCenter - p.pos).rotated(turn);
      const Vec2 axis = g.slider.axis.rotated(turn), side{-axis.y, axis.x};
      const Vec2 plateHalf = rotatedHalf(g.slider.halfExtents, g.slider.axis);
      if (t.kind == game::PartKind::Spring) {
        r.box(baseCenter, g.baseHalf, turn, paint(kSteelDark), 0.003f);
        // zwoje: zygzak od podstawy do płytki, ściśnięty razem z nią
        const Vec2 from = baseCenter + axis * 0.008f, to = plate - axis * g.slider.halfExtents.y;
        constexpr int kTurns = 7;
        Vec2 prev = from;
        for (int i = 1; i <= 2 * kTurns; ++i) {
          const float f = static_cast<float>(i) / (2 * kTurns);
          const float swing = i == 2 * kTurns ? 0.f : (i % 2 == 0 ? -1.f : 1.f) * 0.026f;
          const Vec2 next = from + (to - from) * f + side * swing;
          r.line(prev, next, 0.003f, paint(kSteel));
          prev = next;
        }
        r.box(plate, plateHalf, turn, paint(kSteel), 0.003f);
      } else {
        // prowadnica: dwie szyny i zaślepki
        const float along = std::max(std::abs(g.baseHalf.x * g.slider.axis.x), std::abs(g.baseHalf.y * g.slider.axis.y));
        for (float s : {-1.f, 1.f}) {
          const Vec2 rail = baseCenter + side * (s * (g.slider.halfExtents.x + 0.005f));
          r.line(rail - axis * along, rail + axis * along, 0.004f, paint(kSteelDark));
        }
        for (float s : {-1.f, 1.f}) {
          r.line(baseCenter + axis * (s * along) - side * 0.028f, baseCenter + axis * (s * along) + side * 0.028f,
                 0.005f, paint(kSteelDark));
        }
        r.box(plate, plateHalf, turn, paint(kSteel), 0.004f);
      }
      break;
    }
    case game::PartKind::Ball: {  // pose: ciało swobodne albo bryła maszyny
      const bool steel = t.material == sim::MaterialId::Steel;
      r.circle(at, t.radius, paint(steel ? kSteel : kWood), turn);
      break;
    }
    default:
      break;
  }
  if (boardLevel != nullptr) return;  // na płytce nóżki i lut rysuje drawBoardLegs, nad ścieżkami
  for (int i = 0; i < static_cast<int>(t.terminals.size()); ++i) {  // zaciski: mosiężna śruba z nacięciem
    const Vec2 pt = terminal(i);
    if (!tint) r.circle(pt, 0.0115f, paint(kOutlineDark));  // ciemna obwódka odcina zacisk
    r.circle(pt, 0.009f, paint(kTerminal));
    r.box(pt, {0.0055f, 0.0012f}, 0.6f + turn, paint(kPin));
  }
}

}  // namespace render::scene

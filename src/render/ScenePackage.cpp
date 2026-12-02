// Rysowanie obudów części na płytce.

#include "render/SceneCommon.h"

namespace render::scene {

void drawPackage(Renderer2D& r, const game::PlacedPart& p, const game::PartType& t, const game::Level& level,
                 const SceneView* v, std::optional<Color> tint, bool bottom) {
  const game::Package& pkg = *t.package;
  const Paint paint{r, tint};
  const float pitch = game::holePitch(level);
  const auto L = [&](Vec2 local) { return p.pos + game::rotateQuarter(local, p.rotationQuarter); };
  const auto H = [&](Vec2 half) {
    const Vec2 h = game::rotateQuarter(half, p.rotationQuarter);
    return Vec2{std::abs(h.x), std::abs(h.y)};
  };
  const Vec2 c = pkg.bodyCenter, h = pkg.bodyHalf;
  const auto body = [&](Vec2 center, Vec2 half, Color color, float corner) {
    r.box(L(center), H(half), 0.f, paint(color), corner);
  };
  if (bottom) {
    outline(r, L(c), H(h), 0.14f * pitch, tint ? *tint : kPackageOutline);
    return;
  }
  // grubsza ciemna krawędź obudowy, korpus odcina się od laminatu i ścieżek
  if (!tint && pkg.style != game::PackageStyle::Axial && pkg.style != game::PackageStyle::DiodeAxial) {
    if (game::packageIsRound(pkg.style)) {  // krążek bez prostokątnego tła
      r.circle(L(c), h.x + 0.16f * pitch, kOutlineDark);
    } else {
      r.box(L(c), H(h + Vec2{0.16f * pitch, 0.16f * pitch}), 0.f, kOutlineDark, 0.2f * pitch);
    }
  }
  const auto ro = readoutOf(v, p.id);
  const bool burnt = ro && ro->broken;
  std::vector<Vec2> pins;
  for (const auto& d : pkg.pins) pins.push_back(L({static_cast<float>(d.first) * pitch, static_cast<float>(d.second) * pitch}));
  const float lead = 0.24f * pitch;  // drut nóżki ok. 0,6 mm
  const auto leadsInHoles = [&] {
    for (const Vec2 at : pins) r.circle(at, 0.5f * lead, paint(kSteel));
  };
  const auto glow = [&](Vec2 at, float radius, Color color, float light) {
    if (light <= 0.01f || tint) return;
    r.circle(at, radius * (1.f + 1.5f * std::sqrt(std::min(light, 2.f))), withAlpha(color, std::min(light, 1.5f) * 0.45f));
  };
  using S = game::PackageStyle;
  switch (pkg.style) {
    case S::Axial:
    case S::DiodeAxial: {  // osiowa: druty do otworów, korpus na środku
      r.line(pins.front(), pins.back(), lead, paint(kSteel));
      const bool diode = pkg.style == S::DiodeAxial;
      const bool zener = diode && t.diode.zenerVolts > 0.0;
      const Color color = burnt ? kCharred
                          : diode ? (zener ? kZenerGlass : kDiodeBody)
                          : t.kind == game::PartKind::Inductor ? kCopperCoil
                          : ro                                 ? kResistorBody
                                                               : kResistorBody;
      body(c, h, color, 0.45f * h.y);
      if (burnt) break;
      if (diode) {  // pasek przy katodzie (nóżka 2, K)
        body(c + Vec2{0.62f * h.x, 0.f}, {0.14f * h.x, h.y}, zener ? kDiodeBody : kDiodeBand, 0.f);
      } else if (t.kind == game::PartKind::Resistor) {
        const auto bands = resistorBands(game::paramValue(t, p, "resistance"));
        const float at[] = {-0.62f, -0.32f, -0.02f, 0.6f};
        for (size_t i = 0; i < 4; ++i) body(c + Vec2{at[i] * h.x, 0.f}, {0.1f * h.x, h.y}, bands[i], 0.f);
      } else {  // cewka: zwoje
        for (int i = -3; i <= 3; ++i) {
          body(c + Vec2{0.25f * static_cast<float>(i) * h.x, 0.f}, {0.03f * h.x, h.y}, kBrassDark, 0.f);
        }
      }
      break;
    }
    case S::Jumper:
      r.line(pins.front(), pins.back(), lead * 1.2f, paint(kSteel));
      break;
    case S::Electrolytic: {  // walec z góry: krążek, pas „−” po stronie minusa, nacięcie krzyżowe
      leadsInHoles();
      r.circle(L(c), h.x, paint(burnt ? kCharred : kCapacitorBody));
      if (burnt) break;
      body(c + Vec2{0.62f * h.x, 0.f}, {0.22f * h.x, 0.5f * h.y}, kElectrolyticStripe, 0.f);
      for (float y : {-0.3f, 0.f, 0.3f}) body(c + Vec2{0.62f * h.x, y * h.y}, {0.12f * h.x, 0.03f * h.y}, kCapacitorBody, 0.f);
      r.line(L(c + Vec2{-0.35f * h.x, 0.f}), L(c + Vec2{0.2f * h.x, 0.f}), 0.05f * pitch, paint(kSteel));
      r.line(L(c + Vec2{-0.075f * h.x, -0.28f * h.y}), L(c + Vec2{-0.075f * h.x, 0.28f * h.y}), 0.05f * pitch, paint(kSteel));
      break;
    }
    case S::Led: {  // kołnierz 5,8 mm z jednym bokiem ściętym przy katodzie; dłuższa nóżka (A) wystaje dalej
      const float light = ro ? static_cast<float>(ro->light) : 0.f;
      leadsInHoles();
      const Color color = burnt ? Color{70, 34, 32} : mix(kLedRed, kLedLit, std::min(light, 1.f));
      r.circle(L(c), h.x, paint(color));
      r.circle(L(c), 0.78f * h.x, paint(mix(color, kSign, 0.12f)));
      r.line(L(c + Vec2{0.86f * h.x, -0.5f * h.y}), L(c + Vec2{0.86f * h.x, 0.5f * h.y}), 0.06f * pitch,
             paint(kPackageBlack));  // ścięcie od strony katody
      glow(L(c), h.x, kLedLit, light);
      break;
    }
    case S::To92:
    case S::To220: {  // korpus czarny; z przodu (−y) płaska strona z napisem, TO-220 z metalową wypustką z tyłu
      leadsInHoles();
      const bool pChannel = t.bjt.pnp || t.mosfet.pChannel;
      const Color mark = t.kind == game::PartKind::Regulator ? kRegulatorMark : pChannel ? kPMark : kNMark;
      if (pkg.style == S::To220) {
        body(c + Vec2{0.f, 0.62f * h.y}, {h.x, 0.38f * h.y}, kSteel, 0.f);
        body(c + Vec2{0.f, -0.38f * h.y}, {h.x, 0.62f * h.y}, burnt ? kCharred : kPackageBlack, 0.f);
      } else {
        body(c, h, burnt ? kCharred : kPackageBlack, 0.9f * h.y);
        body(c + Vec2{0.f, -0.8f * h.y}, {h.x, 0.2f * h.y}, burnt ? kCharred : kPackageBlack, 0.f);
      }
      if (burnt) break;
      body(c + Vec2{0.f, -0.9f * h.y}, {0.8f * h.x, 0.06f * h.y}, mark, 0.f);  // nadruk na płaskiej stronie
      break;
    }
    case S::Dip8: {
      leadsInHoles();
      body(c, h, burnt ? kCharred : kPackageBlack, 0.08f * h.y);
      if (burnt) break;
      r.circle(L(c + Vec2{-h.x, 0.f}), 0.28f * h.y, paint(kDipNotch));      // wcięcie przy nóżce 1
      r.circle(L(c + Vec2{-0.72f * h.x, -0.55f * h.y}), 0.1f * h.y,
               paint(kSteelDark));  // kropka nóżki 1
      const Color mark = t.opamp.comparatorHysteresisV > 0.0 ? kComparatorMark : kNMark;
      body(c + Vec2{0.1f * h.x, 0.f}, {0.55f * h.x, 0.05f * h.y}, mark, 0.f);
      break;
    }
    case S::Bridge: {  // mostek w linii: znaki ~ + − ~ nad nóżkami
      leadsInHoles();
      body(c, h, burnt ? kCharred : kPackageBlack, 0.2f * h.y);
      if (burnt) break;
      const float s = 0.28f * pitch, w = 0.07f * pitch;
      for (size_t i = 0; i < pins.size() && i < 4; ++i) {
        const Vec2 at = L(Vec2{static_cast<float>(pkg.pins[i].first) * pitch, 0.45f * h.y});
        const Vec2 x = game::rotateQuarter({s, 0.f}, p.rotationQuarter), y = game::rotateQuarter({0.f, s}, p.rotationQuarter);
        if (i == 1) {  // +
          r.line(at - x, at + x, w, paint(kPlus));
          r.line(at - y, at + y, w, paint(kPlus));
        } else if (i == 2) {  // −
          r.line(at - x, at + x, w, paint(kSign));
        } else {  // ~
          r.line(at - x, at - x * 0.3f + y * 0.4f, w, paint(kSign));
          r.line(at - x * 0.3f + y * 0.4f, at + x * 0.3f - y * 0.4f, w, paint(kSign));
          r.line(at + x * 0.3f - y * 0.4f, at + x, w, paint(kSign));
        }
      }
      break;
    }
    case S::MotorCan: {  // puszka silnika z boku: stalowy płaszcz, pokrywa szczotek przy blaszkach, wał z przodu
      for (size_t i = 0; i < pkg.pins.size(); ++i) {  // blaszki od otworów do pokrywy
        const Vec2 pin{static_cast<float>(pkg.pins[i].first) * pitch, static_cast<float>(pkg.pins[i].second) * pitch};
        r.line(L(pin), L(pin + Vec2{0.f, 1.6f * pitch}), 0.4f * pitch, paint(kCopperCoil));
      }
      leadsInHoles();
      body(c, h, burnt ? kCharred : kSteel, 0.35f * h.x);
      if (burnt) break;
      body(c - Vec2{0.f, 0.8f * h.y}, {0.9f * h.x, 0.2f * h.y}, kTerminalBlockBody, 0.05f * h.y);
      body(c + Vec2{0.f, 1.12f * h.y}, {0.1f * h.x, 0.14f * h.y}, kSteelDark, 0.f);  // wał
      body(c + Vec2{0.f, 0.3f * h.y}, {0.92f * h.x, 0.04f * h.y}, kSteelDark, 0.f);    // przetłoczenie
      const float s = 0.36f * pitch, w = 0.13f * pitch;
      const std::vector<std::string> marks = game::terminalMarks(t);
      for (size_t i = 0; i < marks.size() && i < pkg.pins.size(); ++i) {  // znak na pokrywie nad blaszką
        const Vec2 at = L({static_cast<float>(pkg.pins[i].first) * pitch, c.y - 0.8f * h.y});
        const Color col = marks[i] == "+" ? kPlus : kSign;
        r.line(at - Vec2{s, 0.f}, at + Vec2{s, 0.f}, w, paint(col));
        if (marks[i] == "+") r.line(at - Vec2{0.f, s}, at + Vec2{0.f, s}, w, paint(col));
      }
      break;
    }
    case S::Transformer: {  // rdzeń EI z blach (szary) i karkas z miedzianymi uzwojeniami w oknie
      leadsInHoles();
      body(c, h, burnt ? kCharred : kSteelDark, 0.05f * h.y);
      if (burnt) break;
      body(c, {0.62f * h.x, 0.78f * h.y}, kCopperCoil, 0.1f * h.y);
      body(c, {0.2f * h.x, h.y}, kSteel, 0.f);  // środkowa kolumna rdzenia nad uzwojeniami
      for (float y : {-0.6f, -0.2f, 0.2f, 0.6f}) {
        body(c + Vec2{0.f, y * h.y}, {0.2f * h.x, 0.02f * h.y}, kSteelDark, 0.f);  // blachy
      }
      break;
    }
    case S::Relay: {
      leadsInHoles();
      body(c, h, burnt ? kCharred : Color{kRelayCase.r, kRelayCase.g, kRelayCase.b}, 0.1f * h.y);
      const bool on = ro && ro->closed;
      body(c + Vec2{0.f, 0.55f * h.y}, {0.7f * h.x, 0.05f * h.y}, kSign, 0.f);
      r.circle(L(c + Vec2{0.75f * h.x, -0.6f * h.y}), 0.1f * h.y, paint(on ? kNo : kSteelDark));
      break;
    }
    case S::Tact: {
      leadsInHoles();
      body(c, h, kTactBody, 0.05f * h.x);
      const bool pressed = ro && ro->closed;
      r.circle(L(c), 0.58f * h.x, paint(pressed ? kSteelDark : kPackageBlack));
      for (float sx : {-0.8f, 0.8f}) {
        for (float sy : {-0.8f, 0.8f}) r.circle(L(c + Vec2{sx * h.x, sy * h.y}), 0.08f * h.x, paint(kSteel));
      }
      break;
    }
    case S::FuseHolder: {  // dwa zaciski i szklana wkładka 5×20 mm z drucikiem
      leadsInHoles();
      for (float sx : {-0.8f, 0.8f}) body(c + Vec2{sx * h.x, 0.f}, {0.2f * h.x, h.y}, kSteel, 0.f);
      body(c, {0.9f * h.x, 0.55f * h.y}, kFuseGlass, 0.5f * h.y);
      if (burnt) {
        r.line(L(c - Vec2{0.6f * h.x, 0.f}), L(c - Vec2{0.1f * h.x, 0.f}), 0.04f * pitch, paint(kCharred));
        r.line(L(c + Vec2{0.15f * h.x, 0.f}), L(c + Vec2{0.6f * h.x, 0.f}), 0.04f * pitch, paint(kCharred));
      } else {
        r.line(L(c - Vec2{0.6f * h.x, 0.f}), L(c + Vec2{0.6f * h.x, 0.f}), 0.04f * pitch, paint(kSteelDark));
      }
      break;
    }
    case S::TerminalBlock: {  // listwa zaciskowa: niebieski korpus, śruby nad otworami
      body(c, h, kTerminalBlockBody, 0.08f * h.y);
      for (size_t i = 0; i < pins.size(); ++i) {
        const Vec2 at = pins[i];
        r.circle(at, 0.5f * pitch, paint(kSteel));
        const Vec2 slot = game::rotateQuarter({0.3f * pitch, 0.3f * pitch}, p.rotationQuarter);
        r.line(at - slot, at + slot, 0.08f * pitch, paint(kSteelDark));
      }
      // znak przy każdym zacisku („+” czerwony, „−” i „~” jasne) na korpusie obok śruby
      const std::vector<std::string> marks = game::terminalMarks(t);
      const float s = 0.36f * pitch, w = 0.13f * pitch;
      const Vec2 x{s, 0.f}, y{0.f, s};  // znaki zawsze prosto na ekranie, niezależnie od obrotu listwy
      for (size_t i = 0; i < marks.size() && i < pins.size(); ++i) {
        const Vec2 at = L(Vec2{static_cast<float>(pkg.pins[i].first) * pitch, c.y - 0.72f * h.y});
        if (marks[i] == "+") {
          r.line(at - x, at + x, w, paint(kPlus));
          r.line(at - y, at + y, w, paint(kPlus));
        } else if (marks[i] == "~") {
          r.line(at - x, at - x * 0.3f + y * 0.4f, w, paint(kSign));
          r.line(at - x * 0.3f + y * 0.4f, at + x * 0.3f - y * 0.4f, w, paint(kSign));
          r.line(at + x * 0.3f - y * 0.4f, at + x, w, paint(kSign));
        } else {
          r.line(at - x, at + x, w, paint(kSign));
        }
      }
      break;
    }
    case S::Slide: {
      leadsInHoles();
      body(c, h, kPackageBlack, 0.1f * h.y);
      const bool closed = ro ? ro->closed : p.closed;
      body(c + Vec2{(closed ? 0.35f : -0.35f) * h.x, 0.f}, {0.3f * h.x, 0.6f * h.y}, kSteel, 0.f);
      break;
    }
    case S::LampSocket: {
      const float light = ro ? static_cast<float>(ro->light) : 0.f;
      leadsInHoles();
      r.circle(L(c), h.x, paint(kSteelDark));
      r.circle(L(c), 0.8f * h.x, paint(burnt ? Color{90, 90, 96} : mix({214, 222, 230}, {255, 236, 190}, light)));
      glow(L(c), 0.8f * h.x, kLampGlow, light);
      break;
    }
  }
  // nóżki pod korpusem widać z góry, jasny lut z ciemną obwódką w każdym otworze nóżki
  const bool legsVisible = pkg.style == S::Axial || pkg.style == S::DiodeAxial || pkg.style == S::TerminalBlock ||
                           pkg.style == S::Jumper;
  if (tint || legsVisible) return;
  // nóżka jako drut, stalowy odcinek od otworu na zewnątrz korpusu (od środka obudowy), z obwódką
  const Vec2 mid = L(c);
  for (const Vec2 at : pins) {
    Vec2 out = at - mid;
    const float len = out.length();
    out = len > 1e-6f ? out * (1.f / len) : game::rotateQuarter({1.f, 0.f}, p.rotationQuarter);
    const Vec2 tip = at - out * (0.55f * pitch);  // drut wchodzi pod korpus
    r.line(at, tip, 0.42f * pitch, kOutlineDark);
    r.circle(at, 0.32f * pitch, kOutlineDark);
    r.line(at, tip, 0.24f * pitch, kSteel);
    r.circle(at, 0.2f * pitch, kSolder);
  }
}

// napis z odcinków (cyfry, przecinek, „V”, spacja), renderer nie ma czcionek. Znak 1 × 2 jednostki,
// `height` to wysokość znaku w metrach; `pos`, środek napisu; `dir`, kierunek pisania (jednostkowy).
}  // namespace render::scene

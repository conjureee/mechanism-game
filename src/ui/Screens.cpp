// Ekrany: menu główne, wybór poziomu, wynik.

#include "ui/Screens.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <imgui.h>

#include "core/Format.h"
#include "ui/Panels.h"
#include "ui/Theme.h"

namespace ui {

namespace {

ImFont* g_light = nullptr;
ImFont* g_semibold = nullptr;

float px(float v) { return v * scale(); }

ImFont* light() { return g_light != nullptr ? g_light : ImGui::GetFont(); }
ImFont* semibold() { return g_semibold != nullptr ? g_semibold : ImGui::GetFont(); }

ImU32 col(int r, int g, int b, float a = 1.f) { return ImGui::GetColorU32(ImVec4{r / 255.f, g / 255.f, b / 255.f, a}); }

using palette::kBrassText;

// Tekst rysowany czcionką w rozmiarze dla skali 1,0 (rozmiar przemnażany przez skalę interfejsu).
void text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const std::string& s, float wrap = 0.f,
          const ImVec4* clip = nullptr) {
  dl->AddText(font, px(size), pos, color, s.c_str(), nullptr, wrap, clip);
}

ImVec2 textSize(ImFont* font, float size, const std::string& s) {
  return font->CalcTextSizeA(px(size), FLT_MAX, 0.f, s.c_str());
}

// Duży przycisk: główny (pełny mosiądz, ciemny tekst, kontrast ~6,8:1) albo drugorzędny (obrys).
bool bigButton(const char* label, bool primary, ImVec2 size) {
  ImGui::PushFont(semibold(), 20.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(12.f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, primary ? 0.f : std::max(1.f, px(1.f)));
  if (primary) {
    ImGui::PushStyleColor(ImGuiCol_Button, palette::kBrass);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette::kBrassHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette::kBrassPressed);
    ImGui::PushStyleColor(ImGuiCol_Text, palette::kTextOnBrass);
  } else {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{1.f, 1.f, 1.f, 0.06f});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{1.f, 1.f, 1.f, 0.12f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{palette::kBrass.x, palette::kBrass.y, palette::kBrass.z, 0.35f});
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{palette::kBrass.x, palette::kBrass.y, palette::kBrass.z, 0.35f});
  }
  const bool clicked = ImGui::Button(label, size);
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(2);
  ImGui::PopFont();
  return clicked;
}

// Okno na cały ekran bez tła, miejsce na treść ekranów menu (tło rysuje renderer).
void beginScreen(const char* id) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::Begin(id, nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImGui::PopStyleVar(2);
}

// Gwiazdka: pięć ramion; zdobyta, mosiądz, niezdobyta, szary obrys.
void drawStar(ImDrawList* dl, ImVec2 c, float r, bool earned) {
  ImVec2 pts[10];
  for (int i = 0; i < 10; ++i) {
    const float a = -1.5707963f + i * 0.62831853f, rr = (i % 2 == 0) ? r : r * 0.45f;
    pts[i] = {c.x + rr * std::cos(a), c.y + rr * std::sin(a)};
  }
  if (earned) {
    dl->AddConcavePolyFilled(pts, 10, ImGui::GetColorU32(palette::kBrass));
  } else {
    dl->AddPolyline(pts, 10, col(110, 118, 130), ImDrawFlags_Closed, std::max(1.f, r * 0.1f));
  }
}

void drawStars(ImDrawList* dl, ImVec2 left, float r, int stars) {
  for (int i = 0; i < 3; ++i) drawStar(dl, {left.x + r + i * r * 2.5f, left.y}, r, i < stars);
}

}  // namespace

void setFonts(ImFont* lightFont, ImFont* semiboldFont) {
  g_light = lightFont;
  g_semibold = semiboldFont;
}

// --- menu główne ---

MenuCommand drawMainMenu() {
  MenuCommand cmd = MenuCommand::None;
  beginScreen("##menu_glowne");
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float left = vp->WorkPos.x + px(140.f);
  float y = vp->WorkPos.y + vp->WorkSize.y * 0.22f;

  text(dl, light(), 104.f, {left - px(6.f), y}, ImGui::GetColorU32(ImGuiCol_Text), "MECHANIZM");
  y += px(124.f);
  dl->AddRectFilled({left, y}, {left + px(84.f), y + px(4.f)}, ImGui::GetColorU32(palette::kBrass), px(2.f));
  y += px(60.f);

  const ImVec2 size{px(400.f), px(60.f)};
  ImGui::SetCursorScreenPos({left, y});
  float row = 0.f;
  for (const MenuEntry& entry : kMainMenuEntries) {
    ImGui::SetCursorScreenPos({left, y + row * (size.y + px(14.f))});
    const std::string label = std::string(entry.label) + "  (" + entry.keyHint + ")";
    if (bigButton(label.c_str(), entry.primary, size)) cmd = entry.command;
    row += 1.f;
  }

  ImGui::End();
  return cmd;
}

// --- ekrany z kartami: wybór poziomu i pokazy ---

namespace {

// Ekran z siatką kart (wspólny dla wyboru poziomu i pokazów). progress: gwiazdki,
// tylko kampania; pokaz ich nie ma.
SelectResult drawCardScreen(const char* id, const char* title, const char* subtitle, const std::vector<LevelCard>& cards,
                            bool progress) {
  SelectResult result;
  beginScreen(id);
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float left = vp->WorkPos.x + px(140.f), right = vp->WorkPos.x + vp->WorkSize.x - px(140.f);
  const float top = vp->WorkPos.y + px(70.f);

  text(dl, light(), 56.f, {left - px(3.f), top}, ImGui::GetColorU32(ImGuiCol_Text), title);
  text(dl, ImGui::GetFont(), 17.f, {left, top + px(76.f)}, ImGui::GetColorU32(ImGuiCol_TextDisabled), subtitle);
  const ImVec2 backSize{px(200.f), px(48.f)};
  ImGui::SetCursorScreenPos({right - backSize.x, top + px(10.f)});
  if (bigButton("Menu  (Esc)", false, backSize)) result.back = true;

  const float cardW = px(380.f), thumbH = cardW * 10.f / 16.f - px(20.f) * 10.f / 16.f, cardH = thumbH + px(170.f);
  const float gap = px(28.f);
  const int columns = std::max(1, static_cast<int>((right - left + gap) / (cardW + gap)));
  const float gridTop = top + px(140.f);
  for (int i = 0; i < static_cast<int>(cards.size()); ++i) {
    const LevelCard& c = cards[i];
    const ImVec2 p0{left + (i % columns) * (cardW + gap), gridTop + (i / columns) * (cardH + gap)};
    const ImVec2 p1{p0.x + cardW, p0.y + cardH};
    ImGui::SetCursorScreenPos(p0);
    ImGui::PushID(c.id.c_str());
    if (ImGui::InvisibleButton("##karta", {cardW, cardH})) result.open = i;
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    const float radius = px(14.f), lift = hovered ? px(4.f) : 0.f;
    const ImVec2 q0{p0.x, p0.y - lift}, q1{p1.x, p1.y - lift};
    dl->AddRectFilled({q0.x, q0.y + px(10.f)}, {q1.x, q1.y + px(10.f)}, col(0, 0, 0, hovered ? 0.45f : 0.32f), radius);
    dl->AddRectFilled(q0, q1, col(32, 37, 45, 0.97f), radius);
    dl->AddRect(q0, q1, hovered ? ImGui::GetColorU32(palette::kBrass) : ImGui::GetColorU32(palette::kLine), radius, 0, std::max(1.f, px(1.5f)));

    const ImVec2 t0{q0.x + px(10.f), q0.y + px(10.f)}, t1{q1.x - px(10.f), q0.y + px(10.f) + thumbH};
    if (c.texture != 0) {
      dl->AddImageRounded(ImTextureRef(static_cast<ImTextureID>(c.texture)), t0, t1, {0.f, 1.f}, {1.f, 0.f},
                          IM_COL32_WHITE, radius - px(4.f));
    } else {
      dl->AddRectFilled(t0, t1, col(24, 28, 34), radius - px(4.f));
    }
    char number[8];
    std::snprintf(number, sizeof(number), "%02d", i + 1);
    dl->AddRectFilled({t0.x + px(10.f), t0.y + px(10.f)}, {t0.x + px(58.f), t0.y + px(42.f)}, col(18, 21, 26, 0.85f),
                      px(8.f));
    text(dl, semibold(), 19.f, {t0.x + px(20.f), t0.y + px(14.f)}, ImGui::GetColorU32(ImGuiCol_Text), number);

    float y = t1.y + px(14.f);
    text(dl, semibold(), 22.f, {q0.x + px(18.f), y}, ImGui::GetColorU32(ImGuiCol_Text), c.name);
    y += px(34.f);
    const ImVec4 clip{q0.x + px(18.f), y, q1.x - px(18.f), y + px(46.f)};
    text(dl, ImGui::GetFont(), 15.f, {q0.x + px(18.f), y}, ImGui::GetColorU32(ImGuiCol_TextDisabled), c.description,
         cardW - px(36.f), &clip);

    if (progress) drawStars(dl, {q0.x + px(18.f), q1.y - px(34.f)}, px(13.f), game::starsFor(c.completed, c.medals, c.thresholds));
  }
  // miejsce na przewijanie, gdy kart jest więcej niż ekran
  const int rows = (static_cast<int>(cards.size()) + columns - 1) / columns;
  ImGui::SetCursorScreenPos({left, gridTop + rows * (cardH + gap)});
  ImGui::Dummy({1.f, px(20.f)});
  ImGui::End();
  return result;
}

}  // namespace

SelectResult drawLevelSelect(const std::vector<LevelCard>& cards) {
  return drawCardScreen("##wybor_poziomu", "Wybierz poziom",
                        "1–9 — wybór poziomu.",
                        cards, true);
}

SelectResult drawDemoSelect(const std::vector<LevelCard>& cards) {
  return drawCardScreen("##wybor_pokazu", "Pokazy",
                        "Gotowe sceny: kliknięcie uruchamia bieg. Sceny mechaniczne to podgląd silnika.  "
                        "1–9 — wybór pokazu.",
                        cards, false);
}

// --- wybór sandboxa ---

namespace {

// Rysunek na karcie: płytka z rastrem otworów albo układ na przewodach w pustej przestrzeni.
void drawSandboxPicture(ImDrawList* dl, ImVec2 t0, ImVec2 t1, game::SandboxKind kind) {
  dl->AddRectFilled(t0, t1, col(24, 28, 34), px(10.f));
  const float w = t1.x - t0.x, h = t1.y - t0.y;
  if (kind == game::SandboxKind::Board) {
    const ImVec2 b0{t0.x + w * 0.14f, t0.y + h * 0.14f}, b1{t1.x - w * 0.1f, t1.y - h * 0.14f};
    dl->AddRectFilled(b0, b1, col(38, 104, 64), px(6.f));
    dl->AddRect(b0, b1, col(96, 170, 118), px(6.f), 0, std::max(1.f, px(2.f)));
    const float step = px(13.f);
    for (float y = b0.y + step; y < b1.y - step * 0.5f; y += step) {
      for (float x = b0.x + step; x < b1.x - step * 0.5f; x += step) dl->AddCircleFilled({x, y}, px(2.2f), col(205, 170, 92), 8);
    }
    // złącze zasilania na lewym brzegu
    const float cy = (b0.y + b1.y) * 0.5f;
    const ImVec2 c0{t0.x + w * 0.04f, cy - px(16.f)}, c1{b0.x + px(10.f), cy + px(16.f)};
    dl->AddRectFilled(c0, c1, col(30, 32, 36), px(3.f));
    dl->AddRect(c0, c1, col(150, 156, 166), px(3.f));
  } else {
    // pusta przestrzeń: bez blatu i nóg, tylko akumulator, rezystor i świecąca LED połączone przewodami
    const float top = t0.y + h * 0.7f;
    // na blacie: akumulator, rezystor i świecąca LED połączone przewodami
    const ImVec2 bat0{t0.x + w * 0.2f, top - px(34.f)}, bat1{t0.x + w * 0.34f, top};
    dl->AddRectFilled(bat0, bat1, col(60, 66, 76), px(3.f));
    dl->AddRect(bat0, bat1, col(150, 156, 166), px(3.f));
    const float ry = top - px(60.f);
    const ImU32 red = col(214, 72, 60), black = col(150, 156, 166);
    dl->AddLine({bat0.x + px(8.f), bat0.y}, {bat0.x + px(8.f), ry}, red, px(2.5f));
    dl->AddLine({bat0.x + px(8.f), ry}, {t0.x + w * 0.46f, ry}, red, px(2.5f));
    dl->AddLine({t0.x + w * 0.58f, ry}, {t0.x + w * 0.74f, ry}, red, px(2.5f));
    dl->AddLine({t0.x + w * 0.74f, ry}, {t0.x + w * 0.74f, top - px(14.f)}, black, px(2.5f));
    dl->AddLine({t0.x + w * 0.74f, top - px(14.f)}, {bat1.x - px(8.f), top - px(14.f)}, black, px(2.5f));
    dl->AddLine({bat1.x - px(8.f), top - px(14.f)}, {bat1.x - px(8.f), bat0.y}, black, px(2.5f));
    dl->AddRectFilled({t0.x + w * 0.46f, ry - px(7.f)}, {t0.x + w * 0.58f, ry + px(7.f)}, col(196, 170, 120), px(5.f));
    dl->AddCircleFilled({t0.x + w * 0.74f, ry}, px(24.f), col(250, 90, 70, 0.18f), 24);
    dl->AddCircleFilled({t0.x + w * 0.74f, ry}, px(11.f), col(250, 90, 70), 20);
  }
}

}  // namespace

SandboxSelectResult drawSandboxSelect(const SandboxChoice& choice) {
  SandboxSelectResult result;
  beginScreen("##wybor_sandboxa");
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float left = vp->WorkPos.x + px(140.f), right = vp->WorkPos.x + vp->WorkSize.x - px(140.f);
  const float top = vp->WorkPos.y + px(70.f);

  text(dl, light(), 56.f, {left - px(3.f), top}, ImGui::GetColorU32(ImGuiCol_Text), "Sandbox");
  text(dl, ImGui::GetFont(), 18.f, {left, top + px(76.f)}, ImGui::GetColorU32(ImGuiCol_Text),
       "Swobodna budowa: wszystkie części bez limitów, bez celu i bez oceny.  1 — Płytka, 2 — Pusta przestrzeń, "
       "Z — złącze płytki, Enter — ostatni wybór.");
  const ImVec2 backSize{px(200.f), px(48.f)};
  ImGui::SetCursorScreenPos({right - backSize.x, top + px(10.f)});
  if (bigButton("Menu  (Esc)", false, backSize)) result.back = true;

  struct Card {
    game::SandboxKind kind;
    const char* id;
    const char* name;
    const char* description;
  };
  const Card cards[] = {
      {game::SandboxKind::Board, "plytka", "Płytka",
       "Duża płytka 41 × 31 otworów. Części stoją w otworach, łączysz je ścieżkami miedzi. Złącze zasilania do wyboru."},
      {game::SandboxKind::Empty, "pusta", "Pusta przestrzeń",
       "Pusta przestrzeń bez stołu i bez terenu. Części w dużej, czytelnej skali, łączysz je przewodami."},
  };
  const float cardW = px(560.f), thumbH = px(240.f), cardH = thumbH + px(220.f), gap = px(36.f);
  const float gridTop = top + px(140.f);
  for (int i = 0; i < 2; ++i) {
    const Card& c = cards[i];
    const ImVec2 p0{left + i * (cardW + gap), gridTop}, p1{p0.x + cardW, p0.y + cardH};
    ImGui::SetCursorScreenPos(p0);
    ImGui::PushID(c.id);
    ImGui::SetNextItemAllowOverlap();  // przyciski złącza leżą na karcie „Płytka”
    if (ImGui::InvisibleButton("##karta", {cardW, cardH})) result.open = c.kind;
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    const bool last = choice.kind == c.kind;
    const float radius = px(14.f), lift = hovered ? px(4.f) : 0.f;
    const ImVec2 q0{p0.x, p0.y - lift}, q1{p1.x, p1.y - lift};
    dl->AddRectFilled({q0.x, q0.y + px(10.f)}, {q1.x, q1.y + px(10.f)}, col(0, 0, 0, hovered ? 0.45f : 0.32f), radius);
    dl->AddRectFilled(q0, q1, col(32, 37, 45, 0.97f), radius);
    dl->AddRect(q0, q1, hovered || last ? ImGui::GetColorU32(palette::kBrass) : ImGui::GetColorU32(palette::kLine), radius, 0,
                std::max(1.f, px(last ? 2.5f : 1.5f)));
    const ImVec2 t0{q0.x + px(10.f), q0.y + px(10.f)}, t1{q1.x - px(10.f), q0.y + px(10.f) + thumbH};
    drawSandboxPicture(dl, t0, t1, c.kind);
    char number[4];
    std::snprintf(number, sizeof(number), "%d", i + 1);
    dl->AddRectFilled({t0.x + px(10.f), t0.y + px(10.f)}, {t0.x + px(46.f), t0.y + px(42.f)}, col(18, 21, 26, 0.85f), px(8.f));
    text(dl, semibold(), 19.f, {t0.x + px(22.f), t0.y + px(14.f)}, ImGui::GetColorU32(ImGuiCol_Text), number);
    if (last) {  // pigułka „Ostatnio”: ciemny tekst na mosiądzu
      const std::string tag = "Ostatnio";
      const ImVec2 ts = textSize(semibold(), 15.f, tag);
      const ImVec2 b1{t1.x - px(10.f), t0.y + px(42.f)}, b0{b1.x - ts.x - px(28.f), t0.y + px(10.f)};
      dl->AddRectFilled(b0, b1, ImGui::GetColorU32(palette::kBrass), px(16.f));
      text(dl, semibold(), 15.f, {b0.x + px(14.f), b0.y + px(6.f)}, ImGui::GetColorU32(palette::kTextOnBrass), tag);
    }
    float y = t1.y + px(14.f);
    text(dl, semibold(), 22.f, {q0.x + px(18.f), y}, ImGui::GetColorU32(ImGuiCol_Text), c.name);
    y += px(34.f);
    const ImVec4 clip{q0.x + px(18.f), y, q1.x - px(18.f), y + px(72.f)};
    text(dl, ImGui::GetFont(), 18.f, {q0.x + px(18.f), y}, ImGui::GetColorU32(ImGuiCol_Text), c.description,
         cardW - px(36.f), &clip);
    if (c.kind == game::SandboxKind::Board) {  // złącze zasilania płytki, na karcie „Płytka”
      y += px(78.f);
      text(dl, semibold(), 17.f, {q0.x + px(18.f), y}, ImGui::GetColorU32(kBrassText), "Złącze zasilania  (Z)");
      y += px(28.f);
      const float bw = (cardW - px(36.f) - px(12.f)) * 0.5f;
      struct SupplyButton {
        game::SandboxSupply supply;
        const char* label;
      };
      const SupplyButton supplies[] = {{game::SandboxSupply::Dc12V, "Zasilacz 12 V DC"},
                                       {game::SandboxSupply::Ac9V, "Transformator 9 V AC"}};
      for (int k = 0; k < 2; ++k) {
        ImGui::SetCursorScreenPos({q0.x + px(18.f) + k * (bw + px(12.f)), y});
        ImGui::PushID(k);
        if (bigButton(supplies[k].label, choice.supply == supplies[k].supply, {bw, px(46.f)})) result.supply = supplies[k].supply;
        ImGui::PopID();
      }
    }
  }
  if (result.supply) result.open.reset();  // klik w przycisk złącza nie otwiera płytki

  ImGui::End();
  return result;
}

// --- wynik przebiegu ---

ResultCommand drawResultScreen(const ResultView& v) {
  ResultCommand cmd = ResultCommand::None;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  float pivotY = 0.5f, atY = 0.5f;  // okno na środku albo przy brzegu dalej od spalonej części
  if (v.avoidScreenY) {
    const bool partHigh = *v.avoidScreenY - vp->WorkPos.y < vp->WorkSize.y * 0.5f;
    pivotY = partHigh ? 1.f : 0.f;
    atY = partHigh ? 0.97f : 0.03f;
  } else {
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->WorkPos, {vp->WorkPos.x + vp->WorkSize.x, vp->WorkPos.y + vp->WorkSize.y},
                                                  col(8, 10, 13, 0.6f));
  }
  const float width = px(620.f);
  ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * atY}, ImGuiCond_Always,
                          {0.5f, pivotY});
  ImGui::SetNextWindowSize({width, 0.f}, ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(32.f), px(28.f)});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(18.f));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, palette::kModalBg);
  ImGui::Begin("##wynik", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  ImGui::PushFont(light(), 44.f);
  ImGui::TextUnformatted(v.checkingVariants ? "Sprawdzam warianty…"
                         : v.referenceRun   ? "Rozwiązanie działa"
                         : v.success        ? "Poziom ukończony"
                                            : "Nie tym razem");
  ImGui::PopFont();
  ImGui::TextDisabled("%s", v.levelName.c_str());
  ImGui::Dummy({1.f, px(10.f)});

  if (v.success && v.referenceRun) {  // wzorzec bez zmian, bez gwiazdek i bez zaliczenia
    ImGui::TextWrapped("To rozwiązanie wzorcowe bez zmian, więc poziom nie jest zaliczony. "
                       "Zmień coś w układzie albo zbuduj go po swojemu i uruchom jeszcze raz.");
  } else if (v.success) {
    const float r = px(26.f);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    drawStars(dl, {o.x, o.y + r}, r, game::starsFor(true, v.report.medals, v.thresholds));
    ImGui::Dummy({1.f, r * 2.f + px(12.f)});
    ImGui::TextDisabled("%s s  ·  %s J  ·  %s zł", formatDecimal(v.outcome.timeS, 2).c_str(),
                        formatDecimal(v.outcome.energyJ, 1).c_str(), formatDecimal(v.outcome.costZl, 0).c_str());
  } else if (v.checkingVariants) {
    ImGui::TextWrapped("Cel spełniony. Ten sam układ przechodzi teraz pozostałe warianty poziomu (%zu z %zu).",
                       v.variants.size(), v.variantsTotal);
  } else {
    ImGui::TextColored(palette::kError, "%s", v.failReason.c_str());
    ImGui::TextWrapped("Sprawdź połączenia, wartości części i to, czy obwód jest zamknięty.");
  }
  if (!v.variants.empty()) {  // każdy wariant z ✓ albo ✗ (znaki rysowane, niezależnie od czcionki)
    ImGui::Dummy({1.f, px(8.f)});
    ImGui::TextDisabled("Warianty");
    for (const game::VariantOutcome& o : v.variants) {
      const float h = ImGui::GetTextLineHeight(), s = h * 0.32f;
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const ImVec2 c{p.x + h * 0.5f, p.y + h * 0.5f};
      if (o.success) {
        const ImU32 ok = ImGui::GetColorU32(kBrassText);
        dl->AddLine({c.x - s, c.y}, {c.x - s * 0.3f, c.y + s * 0.7f}, ok, px(2.f));
        dl->AddLine({c.x - s * 0.3f, c.y + s * 0.7f}, {c.x + s, c.y - s * 0.8f}, ok, px(2.f));
      } else {
        const ImU32 bad = ImGui::GetColorU32(palette::kError);
        dl->AddLine({c.x - s, c.y - s}, {c.x + s, c.y + s}, bad, px(2.f));
        dl->AddLine({c.x - s, c.y + s}, {c.x + s, c.y - s}, bad, px(2.f));
      }
      ImGui::Dummy({h * 1.2f, h});
      ImGui::SameLine();
      if (o.success) {
        ImGui::TextUnformatted(o.name.c_str());
      } else {
        ImGui::TextWrapped("%s — %s", o.name.c_str(), o.failReason.c_str());
      }
    }
  }
  ImGui::Dummy({1.f, px(14.f)});

  const float avail = ImGui::GetContentRegionAvail().x, spacing = px(12.f);
  const ImVec2 wide{(avail - spacing) * 0.5f, px(52.f)};
  if (v.success) {
    if (bigButton(v.hasNext ? "Następny poziom  (Enter)" : "Wybór poziomu  (Enter)", true, wide)) {
      cmd = v.hasNext ? ResultCommand::Next : ResultCommand::Menu;
    }
    ImGui::SameLine(0.f, spacing);
    if (bigButton("Popraw  (Spacja)", false, wide)) cmd = ResultCommand::Retry;
  } else {
    if (bigButton("Spróbuj ponownie  (Spacja)", true, wide)) cmd = ResultCommand::Retry;
    ImGui::SameLine(0.f, spacing);
    if (bigButton("Wybór poziomu  (Esc)", false, wide)) cmd = ResultCommand::Menu;
    if (v.canShowSolution && bigButton("Pokaż rozwiązanie", false, {avail, px(44.f)})) cmd = ResultCommand::ShowSolution;
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
  return cmd;
}

}  // namespace ui

// Rysowanie wykresów serii.

#include "ui/Plots.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "core/Format.h"
#include "ui/Panels.h"
#include "ui/Theme.h"

namespace ui {
namespace {

float u(float v) { return v * scale(); }  // wymiary dla 1080 px wysokości

ImU32 u32(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

std::string number(double v, const char* unit) {
  const double a = std::abs(v);
  if (a < 0.005) v = 0.0;  // bez „-0,00”
  return formatDecimal(v, a >= 100.0 ? 0 : (a >= 10.0 ? 1 : 2)) + " " + unit;
}

}  // namespace

void plotSeries(const char* label, const std::vector<PlotSeries>& series, const char* unit, float height) {
  ImGui::TextUnformatted(label);
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const ImVec2 size{width, u(height)};
  ImGui::Dummy({size.x, size.y + ImGui::GetTextLineHeight()});  // pod ramką: wiersz na zakres wartości i czasu
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImU32 grid = u32(palette::kLine);
  const ImU32 axis = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const ImVec2 end{origin.x + size.x, origin.y + size.y};
  draw->AddRect(origin, end, grid);

  // zakresy: wartość zero zawsze na wykresie, czas od najstarszej do najnowszej próbki
  double lo = 0.0, hi = 0.0, t0 = 1e300, t1 = -1e300;
  size_t points = 0;
  for (const PlotSeries& s : series) {
    const game::History& h = *s.history;
    for (size_t i = 0; i < h.size(); ++i) {
      lo = std::min(lo, h.v(i));
      hi = std::max(hi, h.v(i));
    }
    if (h.size() > 0) {
      t0 = std::min(t0, h.t(0));
      t1 = std::max(t1, h.t(h.size() - 1));
      points += h.size();
    }
  }
  if (points < 2) {
    draw->AddText({origin.x + u(8.f), origin.y + u(6.f)}, axis, "Czekam na próbki…");
  } else {
    if (hi - lo < 1e-9) hi = lo + 1.0;
    // szum przy zerze nie rozciąga osi: odchylenie poniżej 0,1 % zakresu liczy się jako zero
    if (-lo < 1e-3 * (hi - lo)) lo = 0.0;
    if (hi < 1e-3 * (hi - lo)) hi = 0.0;
    if (hi - lo < 1e-9) hi = lo + 1.0;
    const double shownLo = lo, shownHi = hi;
    const double pad = (hi - lo) * 0.08;  // zapas osi tylko do rysowania
    if (hi > 0.0) hi += pad;
    if (lo < 0.0) lo -= pad;
    const double dt = std::max(t1 - t0, 1e-9);
    const float inset = u(2.f);
    auto mapX = [&](double t) { return origin.x + inset + static_cast<float>((t - t0) / dt) * (size.x - 2 * inset); };
    auto mapY = [&](double v) { return end.y - inset - static_cast<float>((v - lo) / (hi - lo)) * (size.y - 2 * inset); };
    for (int i = 1; i < 4; ++i) {
      const float y = origin.y + size.y * static_cast<float>(i) / 4.f;
      draw->AddLine({origin.x, y}, {end.x, y}, grid);
    }
    if (lo < 0.0 && hi > 0.0) draw->AddLine({origin.x, mapY(0.0)}, {end.x, mapY(0.0)}, axis);  // linia zera
    const float thickness = std::max(1.f, u(1.5f));
    for (const PlotSeries& s : series) {
      const game::History& h = *s.history;
      for (size_t i = 0; i < h.size(); ++i) draw->PathLineTo({mapX(h.t(i)), mapY(h.v(i))});
      draw->PathStroke(u32(s.color), ImDrawFlags_None, thickness);
    }
    // zakres wartości i czasu pod ramką, żeby linie nie przecinały napisów
    const std::string range = number(shownLo, unit) + " … " + number(shownHi, unit);
    draw->AddText({origin.x, end.y + u(1.f)}, axis, range.c_str());
    const std::string span = formatDecimal(t0, 1) + " – " + formatDecimal(t1, 1) + " s";
    const ImVec2 spanSize = ImGui::CalcTextSize(span.c_str());
    draw->AddText({end.x - spanSize.x, end.y + u(1.f)}, axis, span.c_str());
  }

  // legenda: kwadrat w kolorze serii, nazwa i ostatnia wartość; dwie serie w wierszu
  const float half = width * 0.5f;
  for (size_t i = 0; i < series.size(); ++i) {
    const PlotSeries& s = series[i];
    if (i % 2 == 1) ImGui::SameLine(half);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float box = ImGui::GetTextLineHeight() * 0.6f;
    ImGui::GetWindowDrawList()->AddRectFilled({at.x, at.y + (ImGui::GetTextLineHeight() - box) * 0.5f},
                                              {at.x + box, at.y + (ImGui::GetTextLineHeight() + box) * 0.5f},
                                              u32(s.color));
    ImGui::Dummy({box, 0.f});
    ImGui::SameLine();
    const game::History& h = *s.history;
    const std::string last = h.size() > 0 ? number(h.v(h.size() - 1), unit) : std::string("–");
    ImGui::Text("%s %s", s.name, last.c_str());
  }
}

void plot(const char* label, const game::History& history, const char* unit) {
  plotSeries(label, {{label, palette::kSeriesKinetic, &history}}, unit, 90.f);
}

void energyBalance(const game::EnergyLine& e) {
  ImGui::TextDisabled("Bilans energii");
  ImGui::Text("%s J = %s J + %s J", formatDecimal(e.suppliedJ, 1).c_str(), formatDecimal(e.storedJ, 1).c_str(),
              formatDecimal(e.dissipatedJ, 1).c_str());
  ImGui::PushTextWrapPos(0.f);
  ImGui::TextDisabled("dostarczona = zmiana zmagazynowanej + rozproszona");
  ImGui::PopTextWrapPos();
  if (e.pinFrictionJ > 0.0) ImGui::TextDisabled("w tym tarcie w łożyskach %s J", formatDecimal(e.pinFrictionJ, 2).c_str());
  if (e.mechanicalFromNothing) ImGui::TextColored(palette::kError, "Energia mechaniczna powstała z niczego");
  const bool off = std::abs(e.residualJ) > 1e-3 * std::abs(e.suppliedJ) + 1e-3;
  const std::string text = "Odchyłka " + formatDecimal(e.residualJ, 3) + " J";
  if (off) {
    ImGui::TextColored(palette::kError, "%s", text.c_str());
  } else {
    ImGui::TextDisabled("%s", text.c_str());
  }
}

void drawPlots(const game::RunHistory& h, bool moving) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - u(12.f), controlsBottom() + u(8.f)}, ImGuiCond_Always,
                          {1.f, 0.f});
  {  // pod oknem biegu tylko tyle, ile zostało do dołu okna gry; reszta się przewija
    const float top = controlsBottom() + u(8.f);
    const float maxH = std::max(u(120.f), vp->WorkPos.y + vp->WorkSize.y - u(12.f) - top);
    ImGui::SetNextWindowSize({u(360.f), 0.f}, ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints({u(360.f), 0.f}, {u(360.f), maxH});
  }
  ImGui::Begin("Wykresy", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
  if (moving) {
    plotSeries("Energia (J)",
               {{"Kinetyczna", palette::kSeriesKinetic, &h.kinetic},
                {"Potencjalna (zmiana)", palette::kSeriesPotential, &h.potential},
                {"Ze źródeł", palette::kSeriesSupplied, &h.supplied},
                {"Rozproszona", palette::kSeriesDissipated, &h.dissipated}},
               "J", 100.f);
  } else {
    plotSeries("Energia (J)",
               {{"Ze źródeł", palette::kSeriesSupplied, &h.supplied},
                {"Rozproszona", palette::kSeriesDissipated, &h.dissipated}},
               "J", 100.f);
  }
  if (moving && h.hasSpeed) plotSeries("Prędkość zaznaczonej części (m/s)", {{"Prędkość", palette::kSeriesKinetic, &h.speed}}, "m/s", 56.f);
  if (h.hasCurrent) plotSeries("Prąd zaznaczonej części (A)", {{"Prąd", palette::kSeriesSupplied, &h.current}}, "A", 56.f);
  if (h.hasForce) plotSeries("Siła w zaznaczonym złączu (N)", {{"Siła", palette::kSeriesDissipated, &h.force}}, "N", 56.f);
  ImGui::End();
}

}  // namespace ui

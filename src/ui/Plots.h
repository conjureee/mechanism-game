// Wykresy pomiarów w czasie (ImDrawList).

#pragma once

#include <vector>

#include <imgui.h>

#include "game/History.h"

namespace ui {

struct PlotSeries {
  const char* name;
  ImVec4 color;
  const game::History* history;
};

// Wykres jednej serii (ImDrawList): oś czasu w sekundach symulacji, jednostka przy wartościach.
void plot(const char* label, const game::History&, const char* unit);
// Kilka serii na wspólnych osiach, z legendą (nazwa i ostatnia wartość).
void plotSeries(const char* label, const std::vector<PlotSeries>&, const char* unit, float height);
// Bilans energii: dostarczona = zmagazynowana + rozproszona oraz odchyłka (na czerwono, gdy dziennik się nie domyka).
void energyBalance(const game::EnergyLine&);
// Okno „Wykresy” w prawej kolumnie pod oknem biegu: energia, a po zaznaczeniu części lub złącza także jej wielkości.
// `moving`: scena ma ruchome bryły; bez nich wykresy energii mechanicznej i prędkości są puste i znikają.
void drawPlots(const game::RunHistory&, bool moving = true);

}  // namespace ui

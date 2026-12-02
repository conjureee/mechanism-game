// Panel inspektora wybranej części.

#include "ui/PanelCommon.h"

namespace ui {

using namespace panel;

void drawInspector(app::Editor& editor, game::Solution& solution, bool editable) {
  if (!editor.selected() && !editor.selectedWire() && !editor.selectedJoint() && !editor.selectedTrace()) return;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + px(12.f), vp->WorkPos.y + vp->WorkSize.y - px(12.f)}, ImGuiCond_Always, {0.f, 1.f});
  fitPanelHeight(px(300.f), vp->WorkPos.y + px(12.f));
  ImGui::Begin("Zaznaczone", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
  std::optional<std::pair<int, int>> layerChange;  // (część, warstwa): stosowana po End, podmienia rozwiązanie
  if (editor.selectedWire()) {
    std::optional<double> change;  // stosowana po rysowaniu, podmienia rozwiązanie
    for (const game::WireDef& w : solution.wires) {
      if (w.id != *editor.selectedWire()) continue;
      const double length = game::wireLength(w);
      ImGui::TextUnformatted("Przewód");
      double mm2 = w.crossSectionMm2;
      if (editable) {
        if (sectionSlider("##przekroj_zaznaczonego", mm2)) change = mm2;
      } else {
        line("Przekrój", value(w.crossSectionMm2, 2, "mm²"));
      }
      line("Długość", value(length, 2, "m"));
      line("Opór", value(copperOhms(length, w.crossSectionMm2), 4, "Ω"));
      line("Cena", value(length * game::wirePricePerM(w.crossSectionMm2), 2, "zł"));
    }
    if (change) editor.setWireSectionOf(*editor.selectedWire(), *change);
  } else if (editor.selectedTrace() && editor.level().board) {
    std::optional<double> change;  // stosowana po rysowaniu, podmienia rozwiązanie
    for (const game::Trace& t : solution.traces) {
      if (t.id != *editor.selectedTrace()) continue;
      const double length = game::traceLengthM(*editor.level().board, t);
      ImGui::TextUnformatted("Ścieżka miedziana");
      double mm = t.widthMm;
      if (editable) {
        if (traceWidthSlider("##szerokosc_zaznaczonej", mm)) change = mm;
      } else {
        line("Szerokość", value(t.widthMm, 1, "mm"));
      }
      line("Długość", value(length * 1e3, 1, "mm"));
      line("Opór", value(game::traceOhms(*editor.level().board, t), 4, "Ω"));
    }
    if (change) editor.setTraceWidthOf(*editor.selectedTrace(), *change);
  } else if (editor.selectedJoint()) {
    const auto joints = game::allJoints(editor.level(), solution);
    for (const game::Joint& joint : joints) {
      const game::Joint* j = &joint;
      if (j->id != *editor.selectedJoint()) continue;
      ImGui::TextUnformatted(j->kind == game::JointKind::Bolt ? "Śruba" : "Sworzeń");
      line("Położenie", formatDecimal(j->pos.x, 2) + "; " + formatDecimal(j->pos.y, 2) + " m");
      line("Łączy", std::to_string(j->parts.size()) + (j->parts.size() == 1 ? " część" : " części") +
                        (j->anchored ? " i teren" : ""));
      const bool own = std::any_of(solution.joints.begin(), solution.joints.end(),
                                   [&](const game::Joint& q) { return q.id == j->id; });
      if (own) line("Cena", value(game::kJointPriceZl, 1, "zł"));
    }
  } else if (const game::PlacedPart* p = editor.findPart(*editor.selected())) {
    const game::PartType* type = game::findPartType(p->type);
    ImGui::TextUnformatted(type ? std::string(type->displayName).c_str() : p->type.c_str());
    line("Położenie", formatDecimal(p->pos.x, 2) + "; " + formatDecimal(p->pos.y, 2) + " m");
    const bool isOwn = std::any_of(solution.parts.begin(), solution.parts.end(),
                                 [&](const game::PlacedPart& q) { return q.id == p->id; });
    // warstwa: zmiana przez walidację edytora, stosowana po rysowaniu (podmienia rozwiązanie)
    constexpr const char* kLayers[] = {"Tył", "Środek", "Przód"};
    if (isOwn && editable) {
      ImGui::TextDisabled("Warstwa");  // trzy przyciski nie mieszczą się od kolumny 110, rząd pod etykietą
      for (int layer = 0; layer < 3; ++layer) {
        if (layer > 0) ImGui::SameLine();
        if (ImGui::RadioButton(kLayers[layer], p->layer == layer) && p->layer != layer) layerChange = {{p->id, layer}};
      }
    } else {
      line("Warstwa", p->layer >= 0 && p->layer < 3 ? kLayers[p->layer] : std::to_string(p->layer).c_str());
    }
    if (type != nullptr && !type->params.empty()) {
      // zmiana idzie przez walidację edytora; stosowana po rysowaniu, bo podmienia rozwiązanie (i `p`)
      std::optional<std::pair<std::string, double>> change;
      if (isOwn && editable) {
        paramSliders(*type, editor.level(), true, p->params,
                     [&](const std::string& key, double v) { change = {key, v}; });
      } else {
        for (const game::ParamDef& def : type->params) {
          line(std::string(def.label).c_str(), paramText(def, game::paramValue(*type, *p, def.key)));
        }
      }
      derivedLines(*type, *p);
      if (isOwn) line("Cena", value(game::partPrice(*type, *p), 0, "zł"));
      if (change) {
        editor.setPartParam(p->id, change->first, change->second);
        ImGui::End();
        return;
      }
    }
    for (game::PlacedPart& own : solution.parts) {
      if (own.id != p->id || !editable) continue;
      if (own.type == "switch") ImGui::Checkbox("Zamknięty", &own.closed);
      if (own.type == "limit_switch") {
        if (ImGui::RadioButton("NO — zwiera, gdy wciśnięta", own.normallyOpen)) own.normallyOpen = true;
        if (ImGui::RadioButton("NC — rozwiera, gdy wciśnięta", !own.normallyOpen)) own.normallyOpen = false;
      }
    }
  }
  ImGui::End();
  if (layerChange) editor.setPartLayer(layerChange->first, layerChange->second);
}

}  // namespace ui

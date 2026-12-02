// Panel palety części.

#include "ui/PanelCommon.h"

namespace ui {

using namespace panel;

void drawDemoWorld(const game::Level& level, double& gravity, bool editable, bool moving) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + px(12.f), vp->WorkPos.y + px(12.f)}, ImGuiCond_Always);
  fitPanelHeight(px(300.f), vp->WorkPos.y + px(12.f));
  ImGui::Begin("Pokaz", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
  if (moving) {
    ImGui::BeginDisabled(!editable);
    gravitySlider(gravity);
    ImGui::EndDisabled();
    ImGui::TextDisabled(editable ? "Zmiana działa od startu (Spacja)." : "Grawitację zmienisz po Reset.");
    ImGui::Separator();
  }
  if (level.board) ImGui::TextDisabled("Tab — góra / spód płytki");
  ImGui::TextDisabled("LPM — zaznacz część (wykres)");
  ImGui::TextDisabled("PPM — przesuń widok, kółko — zoom");
  ImGui::End();
}

bool drawPalette(app::Editor& editor, const game::Level& level, bool editable, game::UiState& uiState) {
  bool uiStateChanged = false;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + px(12.f), vp->WorkPos.y + px(12.f)}, ImGuiCond_Always);
  fitPanelHeight(px(300.f), vp->WorkPos.y + px(12.f));
  ImGui::Begin("Części", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
  ImGui::BeginDisabled(!editable);
  const bool selecting = editor.tool() == app::Tool::Select;
  if (iconSelectable("Zaznaczanie (Esc)", selecting, Icon::Select)) editor.cancel();
  // wyszukiwarka: Ctrl+F przenosi kursor, Esc czyści (a pustą zostawia)
  if (editable && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) ImGui::SetKeyboardFocusHere();
  char searchBuffer[64];
  std::snprintf(searchBuffer, sizeof(searchBuffer), "%s", editor.search().c_str());
  ImGui::SetNextItemWidth(-1.f);
  if (ImGui::InputTextWithHint("##szukaj", "Szukaj części… (Ctrl+F)", searchBuffer, sizeof(searchBuffer),
                               ImGuiInputTextFlags_EscapeClearsAll)) {
    editor.setSearch(searchBuffer);
  }
  // wiersze w kolejności klawiszy 1-9 (app::PaletteItem): grupy, w grupie przewód pierwszy, potem części
  editor.setCollapsedGroups(uiState.collapsedGroups);  // klawisze 1-9 liczą tylko widoczne wiersze
  const std::vector<app::PaletteItem> items = editor.paletteRows();
  const bool searching = editor.search().find_first_not_of(" 	") != std::string::npos;
  if (items.empty()) ImGui::TextDisabled("Brak części pasujących do wyszukiwania.");
  bool groupOpen = true;
  std::optional<game::PartGroup> currentGroup;
  for (const app::PaletteItem& item : items) {
    if (currentGroup != item.group) {  // nagłówek grupy; w wyszukiwaniu grupy z trafieniami są otwarte
      currentGroup = item.group;
      const std::string id(game::groupId(item.group));
      const bool collapsed = uiState.collapsedGroups.count(id) > 0;
      ImGui::SetNextItemOpen(searching || !collapsed, ImGuiCond_Always);
      groupOpen = ImGui::CollapsingHeader(std::string(game::groupName(item.group)).c_str());
      if (!searching && groupOpen == collapsed) {  // kliknięcie przełączyło grupę
        if (collapsed) uiState.collapsedGroups.erase(id);
        else uiState.collapsedGroups.insert(id);
        uiStateChanged = true;
      }
    }
    if (!groupOpen) continue;
    if (item.kind == app::PaletteItem::Kind::Wire) {
      const std::string wire = "Przewód " + value(editor.wireSection(), 2, "mm²") +
                               (level.sandbox ? std::string() : "  (zostało " + formatDecimal(editor.remainingWireM(), 2) + " m)");
      if (iconSelectable(wire, editor.tool() == app::Tool::Wire, Icon::Wire)) editor.selectWireTool();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) descriptionTooltip("Przewód", kWireDescription);
      continue;
    }
    if (item.kind == app::PaletteItem::Kind::Trace) {
      const std::string trace = "Ścieżka miedziana " + value(editor.traceWidth(), 1, "mm");
      if (iconSelectable(trace, editor.tool() == app::Tool::Trace, Icon::Wire)) editor.selectTraceTool();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) descriptionTooltip("Ścieżka miedziana", kTraceDescription);
      continue;
    }
    const std::string& typeId = item.typeId;
    const game::PartType* type = game::findPartType(typeId);
    if (type == nullptr) continue;
    game::PlacedPart sample{0, typeId, {}};
    sample.params = editor.paramsFor(typeId);  // cena przy obecnych ustawieniach suwaków
    const std::string price = formatDecimal(game::partPrice(*type, sample), 0) + " zł";
    const std::string label = std::string(type->displayName) + "  (" +
                              (level.sandbox ? price : "zostało " + std::to_string(editor.remaining(typeId)) + ", " + price) +
                              ")";
    ImGui::BeginDisabled(!item.enabled);
    const bool active = editor.tool() == app::Tool::Place && editor.placeType() == typeId;
    if (iconSelectable(label, active, iconFor(*type))) editor.selectPartType(typeId);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) descriptionTooltip(type->displayName, type->description, level.board ? game::pinoutText(*type) : std::string{});
  }
  if (editor.tool() == app::Tool::Wire) {
    ImGui::Separator();
    ImGui::TextDisabled("Nowy przewód");
    double mm2 = editor.wireSection();
    if (sectionSlider("##przekroj_nowego", mm2)) editor.setWireSection(mm2);
    line("Opór", value(copperOhms(1.0, editor.wireSection()), 4, "Ω/m"));
    line("Cena", value(game::wirePricePerM(editor.wireSection()), 2, "zł/m"));
  }
  if (editor.tool() == app::Tool::Trace && level.board) {
    ImGui::Separator();
    ImGui::TextDisabled("Nowa ścieżka");
    double mm = editor.traceWidth();
    if (traceWidthSlider("##szerokosc_nowej", mm)) editor.setTraceWidth(mm);
    line("Opór", value(traceOhmsOf(level.board->pitchM, editor.traceWidth()), 4, "Ω na oczko"));
  }
  const game::PartType* placing = editor.tool() == app::Tool::Place ? game::findPartType(editor.placeType()) : nullptr;
  if (placing != nullptr && !placing->params.empty()) {
    ImGui::Separator();
    ImGui::TextDisabled("Nowa część: %s", std::string(placing->displayName).c_str());
    paramSliders(*placing, level, true, editor.placeParams(),
                 [&](const std::string& key, double v) { editor.setPlaceParam(key, v); });
    game::PlacedPart sample{0, editor.placeType(), {}};
    sample.params = editor.placeParams();
    derivedLines(*placing, sample);
    line("Cena", value(game::partPrice(*placing, sample), 0, "zł"));
  }
  // sandbox nie ma mechaniki w palecie, więc bez suwaka grawitacji
  ImGui::EndDisabled();
  ImGui::Separator();
  ImGui::TextDisabled(level.board ? "LPM — postaw / zaznacz / ścieżka" : "LPM — postaw / zaznacz / przewód");
  ImGui::TextDisabled("PPM — przesuń widok, kółko — zoom");
  ImGui::TextDisabled("R — obróć, Delete — usuń");
  if (level.board) ImGui::TextDisabled("Tab — góra / spód płytki");
  ImGui::TextDisabled("1–9 — wybór z widocznej listy, Q / E — suwak");
  for (const std::string& e : editor.lastErrors()) ImGui::TextColored(kErrorColor, "%s", e.c_str());
  ImGui::End();
  return uiStateChanged;
}

}  // namespace ui

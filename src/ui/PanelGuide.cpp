// Panel Poradnika.

#include "ui/PanelCommon.h"

namespace ui {

using namespace panel;

namespace {
constexpr float kGuideListW = 300.f, kGuideCardW = 440.f, kGuideMargin = 12.f;
}  // namespace

float guidePanelsRight() { return px(kGuideMargin + kGuideListW + kGuideMargin + kGuideCardW + kGuideMargin); }

GuideAction drawGuide(const GuideView& v) {
  GuideAction action;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float maxH = vp->WorkSize.y - px(2.f * kGuideMargin);
  // --- lista części: jak paleta (wyszukiwarka, grupy, wiersze z miniaturą) ---
  ImGui::SetNextWindowPos({vp->WorkPos.x + px(kGuideMargin), vp->WorkPos.y + px(kGuideMargin)}, ImGuiCond_Always);
  ImGui::SetNextWindowSizeConstraints({px(kGuideListW), 0.f}, {px(kGuideListW), maxH});
  ImGui::Begin("Poradnik", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_AlwaysAutoResize);
  if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) ImGui::SetKeyboardFocusHere();
  char searchBuffer[64];
  std::snprintf(searchBuffer, sizeof(searchBuffer), "%s", v.search.c_str());
  ImGui::SetNextItemWidth(px(kGuideListW) - 2.f * ImGui::GetStyle().WindowPadding.x);
  if (ImGui::InputTextWithHint("##szukaj", "Szukaj części… (Ctrl+F)", searchBuffer, sizeof(searchBuffer),
                               ImGuiInputTextFlags_EscapeClearsAll)) {
    action.search = searchBuffer;
  }
  if (v.parts.empty()) ImGui::TextDisabled("Brak części pasujących do wyszukiwania.");
  std::optional<game::PartGroup> group;
  for (const std::string& id : v.parts) {
    const game::PartType* type = game::findPartType(id);
    if (type == nullptr) continue;
    if (group != type->group) {  // nagłówek grupy jak w palecie; w poradniku grupy są zawsze otwarte
      group = type->group;
      ImGui::SetNextItemOpen(true, ImGuiCond_Always);
      ImGui::CollapsingHeader(std::string(game::groupName(type->group)).c_str());
    }
    if (iconSelectable(std::string(type->displayName), id == v.selected, iconFor(*type))) action.open = id;
  }
  ImGui::Separator();
  ImGui::TextDisabled("1–9 — wybór z widocznej listy, Q / E — suwak");
  ImGui::TextDisabled("PPM — przesuń widok, kółko — zoom");
  if (ImGui::Button("Menu (Esc)", {px(kGuideListW) - 2.f * ImGui::GetStyle().WindowPadding.x, 0.f})) action.back = true;
  ImGui::End();

  // --- karta wybranej części ---
  const game::PartType* type = game::findPartType(v.selected);
  if (type == nullptr) return action;
  ImGui::SetNextWindowPos({vp->WorkPos.x + px(kGuideMargin + kGuideListW + kGuideMargin), vp->WorkPos.y + px(kGuideMargin)},
                          ImGuiCond_Always);
  ImGui::SetNextWindowSizeConstraints({px(kGuideCardW), 0.f}, {px(kGuideCardW), maxH});
  const std::string title = std::string(type->displayName) + "###karta_poradnika";
  ImGui::Begin(title.c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                           ImGuiWindowFlags_AlwaysAutoResize);
  const float wrap = px(kGuideCardW) - 2.f * ImGui::GetStyle().WindowPadding.x;
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
  ImGui::TextUnformatted(std::string(v.text).c_str());
  ImGui::PopTextWrapPos();

  ImGui::Separator();
  ImGui::TextDisabled("Wzór");
  ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.5f);
  ImGui::TextColored(palette::kBrassText, "%s", std::string(v.formula).c_str());
  ImGui::PopFont();
  ImGui::TextDisabled("%s", std::string(v.formulaNote).c_str());

  ImGui::Separator();
  ImGui::TextDisabled("Obudowa i nóżki");
  if (v.picture != 0) {
    const ImVec2 size{wrap, wrap / std::max(0.5f, v.pictureAspect)};
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::Image(ImTextureRef(static_cast<ImTextureID>(v.picture)), size, {v.uv0x, 1.f - v.uv0y}, {v.uv1x, 1.f - v.uv1y});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (const GuidePin& pin : v.pins) {  // podpis pod nóżką: ciemna pigułka z jasnym tekstem
      const float fontSize = ImGui::GetFontSize() * 1.3f;  // czytelne także przy gęstych nóżkach (TO-92, DIP-8)
      const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.f, pin.label.c_str());
      const float pad = px(3.f);
      const ImVec2 c{p0.x + pin.x * size.x, p0.y + pin.y * size.y};
      const ImVec2 at{c.x - ts.x * 0.5f, c.y + px(8.f)};
      dl->AddCircle(c, px(5.f), ImGui::GetColorU32(palette::kBrassLight), 16, std::max(1.f, px(1.5f)));
      dl->AddRectFilled({at.x - pad, at.y - pad}, {at.x + ts.x + pad, at.y + ts.y + pad},
                        ImGui::GetColorU32(ImVec4(palette::kTextOnBrass.x, palette::kTextOnBrass.y, palette::kTextOnBrass.z, 0.85f)),
                        px(3.f));
      dl->AddText(ImGui::GetFont(), fontSize, at, ImGui::GetColorU32(palette::kBrassLight), pin.label.c_str());
    }
  }
  pinoutLine(v.pinout);

  ImGui::Separator();
  ImGui::TextDisabled("Żywy obwód");
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
  ImGui::TextUnformatted(v.caption.c_str());
  ImGui::PopTextWrapPos();
  if (!v.sliderTexts.empty()) {
    int index = v.sliderIndex;
    fieldLabel(v.sliderLabel.c_str(), 170.f);
    if (ImGui::SliderInt("##suwak_poradnika", &index, 0, static_cast<int>(v.sliderTexts.size()) - 1,
                         v.sliderTexts[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(v.sliderTexts.size()) - 1))].c_str(),
                         ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput) &&
        index != v.sliderIndex) {
      action.slider = index;
    }
  }
  ImGui::TextDisabled("%s", v.meterLabel.c_str());
  ImGui::SameLine(px(170.f));
  ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.35f);
  ImGui::TextUnformatted(v.meterText.c_str());
  ImGui::PopFont();
  if (!v.burnt.empty()) ImGui::TextColored(kErrorColor, "Spaliła się: %s", v.burnt.c_str());
  if (v.plot != nullptr) plot(v.meterLabel.c_str(), *v.plot, v.plotUnit);
  ImGui::TextDisabled("Zmiana suwaka uruchamia obwód od nowa.");
  ImGui::End();
  return action;
}

}  // namespace ui

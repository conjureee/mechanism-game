// Motyw ImGui i paleta kolorów.

#include "ui/Theme.h"

#include <imgui.h>

namespace ui {

namespace {

ImVec4 rgb(int r, int g, int b, float a = 1.f) { return {r / 255.f, g / 255.f, b / 255.f, a}; }

}  // namespace

void applyTheme(ImGuiStyle& style) {
  style = ImGuiStyle();
  ImGui::StyleColorsDark(&style);

  style.WindowRounding = 8.f;
  style.ChildRounding = 6.f;
  style.FrameRounding = 5.f;
  style.PopupRounding = 6.f;
  style.GrabRounding = 4.f;
  style.ScrollbarRounding = 6.f;
  style.WindowBorderSize = 1.f;
  style.FrameBorderSize = 0.f;
  style.WindowPadding = {12.f, 10.f};
  style.FramePadding = {8.f, 4.f};
  style.ItemSpacing = {8.f, 6.f};
  style.ItemInnerSpacing = {6.f, 4.f};
  style.GrabMinSize = 12.f;
  style.SeparatorTextBorderSize = 1.f;

  const ImVec4 panel = rgb(28, 32, 38, 0.95f);
  const ImVec4 frame = rgb(38, 43, 51);
  const ImVec4 line = palette::kLine;
  const ImVec4 brass = palette::kBrass;
  const ImVec4 brassLight = palette::kBrassLight;

  ImVec4* c = style.Colors;
  c[ImGuiCol_Text] = palette::kText;
  c[ImGuiCol_TextDisabled] = rgb(138, 144, 153);
  c[ImGuiCol_WindowBg] = panel;
  c[ImGuiCol_PopupBg] = rgb(30, 34, 41, 0.98f);
  c[ImGuiCol_Border] = rgb(58, 65, 75, 0.7f);
  c[ImGuiCol_TitleBg] = rgb(35, 40, 47);
  c[ImGuiCol_TitleBgActive] = rgb(43, 50, 59);
  c[ImGuiCol_TitleBgCollapsed] = rgb(35, 40, 47, 0.8f);
  c[ImGuiCol_FrameBg] = frame;
  c[ImGuiCol_FrameBgHovered] = rgb(47, 53, 64);
  c[ImGuiCol_FrameBgActive] = rgb(54, 61, 73);
  c[ImGuiCol_Button] = rgb(201, 162, 74, 0.45f);  // jasny tekst na mosiądzu: kontrast ≥ 4,5:1
  c[ImGuiCol_ButtonHovered] = rgb(201, 162, 74, 0.60f);
  c[ImGuiCol_ButtonActive] = rgb(201, 162, 74, 0.80f);
  c[ImGuiCol_Header] = rgb(201, 162, 74, 0.35f);
  c[ImGuiCol_HeaderHovered] = rgb(201, 162, 74, 0.22f);
  c[ImGuiCol_HeaderActive] = rgb(201, 162, 74, 0.50f);
  c[ImGuiCol_SliderGrab] = brass;
  c[ImGuiCol_SliderGrabActive] = brassLight;
  c[ImGuiCol_CheckMark] = brassLight;
  c[ImGuiCol_Separator] = line;
  c[ImGuiCol_SeparatorHovered] = brass;
  c[ImGuiCol_SeparatorActive] = brassLight;
  c[ImGuiCol_ResizeGrip] = rgb(201, 162, 74, 0.2f);
  c[ImGuiCol_ResizeGripHovered] = rgb(201, 162, 74, 0.5f);
  c[ImGuiCol_ResizeGripActive] = brass;
  c[ImGuiCol_ScrollbarBg] = rgb(28, 32, 38, 0.6f);
  c[ImGuiCol_ScrollbarGrab] = line;
  c[ImGuiCol_TextSelectedBg] = rgb(201, 162, 74, 0.35f);
  c[ImGuiCol_NavCursor] = brass;
}

}  // namespace ui

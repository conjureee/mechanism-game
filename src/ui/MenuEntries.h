// Pozycje menu głównego (bez SDL i ImGui).

#pragma once

#include <array>
#include <string>

namespace ui {

// Menu główne, jedno źródło dla ekranu.

inline constexpr const char* kGameTitle = "Mechanizm";
inline constexpr const char* kDemoPreviewNote = "Podgląd silnika: tak gra może się rozwijać";

enum class MenuCommand { None, Play, Sandbox, Guide, Demos, Quit };

struct MenuEntry {
  MenuCommand command;
  const char* label;    // „Graj”
  const char* keyHint;  // „Enter”
  bool primary;
};

inline constexpr std::array<MenuEntry, 5> kMainMenuEntries{{
    {MenuCommand::Play, "Graj", "Enter", true},
    {MenuCommand::Sandbox, "Sandbox", "F3", false},
    {MenuCommand::Guide, "Poradnik", "F5", false},  // karta każdej części z żywym obwodem
    {MenuCommand::Demos, "Pokazy", "F4", false},
    {MenuCommand::Quit, "Wyjście", "Esc", false},
}};

// Opis karty pokazu: „na co patrzeć”; scena mechaniczna (podgląd silnika) ma na górze tę zapowiedź.
inline std::string demoCardDescription(const std::string& watchFor, bool enginePreview) {
  return enginePreview ? std::string(kDemoPreviewNote) + ". " + watchFor : watchFor;
}

}  // namespace ui

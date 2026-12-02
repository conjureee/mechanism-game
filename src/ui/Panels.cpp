// Panele biegu i budowy: pasek sterowania, odczyty, podpowiedzi.

#include "ui/Panels.h"
#include "ui/PanelCommon.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>

#include <imgui.h>

#include "core/Format.h"
#include "core/Units.h"
#include "game/Board.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "ui/Plots.h"
#include "ui/Theme.h"

namespace ui {

using namespace panel;

Command drawControls(const game::Level& level, const RunState& s, const std::vector<std::string>& startErrors) {
  Command cmd = Command::None;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - px(12.f), vp->WorkPos.y + px(12.f)}, ImGuiCond_Always, {1.f, 0.f});
  fitPanelHeight(px(360.f), vp->WorkPos.y + px(12.f));
  ImGui::Begin(level.name.c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
  ImGui::TextWrapped("%s", level.description.c_str());
  ImGui::Separator();
  if (!s.running) {
    if (ImGui::Button("Start (Spacja)", {-1.f, 0.f})) cmd = Command::Start;
  } else {
    if (ImGui::Button(s.paused ? "Wznów" : "Pauza", {px(168.f), 0.f})) cmd = Command::Pause;
    ImGui::SameLine();
    if (ImGui::Button("Reset (Spacja)", {-1.f, 0.f})) cmd = Command::Reset;
  }
  line("Czas", level.sandbox ? value(s.timeS, 1, "s") : value(s.timeS, 1, "s") + " z " + value(level.timeLimitS, 0, "s"));
  if (s.running) {
    if (!level.sandbox) {  // cel „spaw”: czas od spawu z wymaganych after_s
      const double need = level.goal.weld    ? level.goal.weld->afterS
                          : level.goal.pulse  ? level.goal.pulse->afterS
                          : level.goal.backup ? level.goal.backup->holdS
                                              : level.goal.holdSeconds;
      double mainsOffAt = level.timeLimitS;  // zasilanie awaryjne: do zaniku sieci nie ma czego odliczać
      if (const auto& bg = level.goal.backup) {
        for (const game::SourceOff& off : level.sourceSchedule) {
          if (off.partId == bg->sourcePartId) mainsOffAt = std::min(mainsOffAt, off.tOffS);
        }
      }
      if (level.goal.backup && s.timeS < mainsOffAt - 1e-9) {
        line("Stan", "Sieć działa — ogniwa czekają");
      } else {
        line(level.goal.weld ? "Po spawie" : level.goal.pulse ? "Po spaleniu" : level.goal.backup ? "Po zaniku sieci" : "W celu", value(s.heldS, 1, "s") + " z " + value(need, 1, "s"));
      }
    }
    line("Energia", value(s.energyJ, 1, "J"));
    energyBalance(s.balance);
  }
  if (s.running && !s.demo) {  // pokaz, bez kroku, tempa i sił
    ImGui::BeginDisabled(!s.paused);
    if (ImGui::Button("Krok", {-1.f, 0.f})) cmd = Command::Step;
    ImGui::EndDisabled();
    ImGui::TextDisabled("Tempo");
    if (ImGui::RadioButton("1×", s.speed == game::SimSpeed::Full)) cmd = Command::SpeedFull;
    ImGui::SameLine();
    if (ImGui::RadioButton("¼×", s.speed == game::SimSpeed::Quarter)) cmd = Command::SpeedQuarter;
    ImGui::SameLine();
    if (ImGui::RadioButton("1/16×", s.speed == game::SimSpeed::Sixteenth)) cmd = Command::SpeedSixteenth;
    bool forces = s.forces;
    if (ImGui::Checkbox("Siły", &forces)) cmd = Command::ToggleForces;
  }
  if (level.board) {  // płytka jednostronna (także w pokazie), części z góry, ścieżki od spodu; w budowie i w biegu
    ImGui::Separator();
    ImGui::TextDisabled("Widok płytki (Tab)");
    if (ImGui::RadioButton("Góra", !s.boardBottom)) cmd = Command::BoardTop;
    ImGui::SameLine();
    if (ImGui::RadioButton("Spód", s.boardBottom)) cmd = Command::BoardBottom;
  }
  if (!level.sandbox && !s.demo && (!s.hints.empty() || s.canShowSolution)) {
    // pomoc, podpowiedzi odsłaniane po jednej, a po nieudanej próbie rozwiązania wzorcowe
    ImGui::Separator();
    ImGui::TextDisabled("Pomoc");
    const int total = static_cast<int>(s.hints.size());
    for (int i = 0; i < std::min(s.hintsShown, total); ++i) ImGui::TextWrapped("%d. %s", i + 1, s.hints[static_cast<size_t>(i)].c_str());
    if (s.hintsShown < total) {
      const std::string label = "Podpowiedź " + std::to_string(s.hintsShown + 1) + " z " + std::to_string(total);
      if (ImGui::Button(label.c_str(), {-1.f, 0.f})) cmd = Command::Hint;
    }
    ImGui::BeginDisabled(s.running);
    if (s.shownSolution < 0) {
      if (s.canShowSolution && ImGui::Button("Pokaż rozwiązanie", {-1.f, 0.f})) cmd = Command::ShowSolution;
    } else {
      ImGui::TextDisabled("Rozwiązanie");
      for (size_t i = 0; i < s.solutionNames.size(); ++i) {  // wybór wyłączny: rodzina rozwiązań
        if (ImGui::RadioButton(s.solutionNames[i].c_str(), s.shownSolution == static_cast<int>(i))) {
          g_pickedSolution = static_cast<int>(i);
          cmd = Command::PickSolution;
        }
      }
      ImGui::TextWrapped("%s", s.explanation.c_str());
      ImGui::TextDisabled("Uruchomione bez zmian nie daje gwiazdek.");
      if (ImGui::Button("Wróć do mojej budowy", {-1.f, 0.f})) cmd = Command::OwnBuild;
    }
    ImGui::EndDisabled();
  }
  for (const std::string& e : startErrors) ImGui::TextColored(kErrorColor, "%s", e.c_str());
  ImGui::Separator();
  if (ImGui::Button(level.sandbox ? "Menu" : "Wybór poziomu", {-1.f, 0.f})) cmd = Command::Menu;
  g_controlsBottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
  ImGui::End();
  return cmd;
}

// Opis części w podpowiedzi: tytuł, linia, zawinięty tekst (jak w podpowiedziach odczytu).
// Opis części: ten sam styl w podpowiedzi wiersza palety i postawionej części (zawinięty, zwykły tekst).
void drawPinTooltip(double newtons, double limitN) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted("Sworzeń");
  ImGui::Separator();
  line("Siła", value(newtons, 1, "N"));
  if (limitN > 0.0) {
    line("Granica", value(limitN, 0, "N"));
    line("Obciążenie", value(newtons / limitN * 100.0, 0, "%"));
  }
  ImGui::EndTooltip();
}

void drawTorqueTooltip(double newtonMeters) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted("Moment silnika");
  ImGui::Separator();
  line("Moment", value(newtonMeters, 3, "N·m"));
  ImGui::EndTooltip();
}

void drawPartTooltip(const std::string& title, const std::string& pinout) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted(title.c_str());
  if (!pinout.empty()) ImGui::Separator();
  pinoutLine(pinout);
  ImGui::EndTooltip();
}

void drawReadoutTooltip(const std::string& title, ReadoutKind kind, const sim::Readout& r, std::string_view description,
                        const std::string& pinout) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted(title.c_str());
  ImGui::Separator();
  // tranzystor: napięcie kolektor-emiter (dren-źródło) i prąd kolektora (drenu) jako wartości bezwzględne,
  // w PNP i kanale P są ujemne w zwykłej pracy, a znak minus czytałby się jak praca odwrotna
  const bool transistor = kind == ReadoutKind::Bjt || kind == ReadoutKind::Mosfet;
  // wzmacniacz: wyjście względem V−; stabilizator: OUT względem GND; prąd wyjścia
  line(kind == ReadoutKind::Bjt ? "|U_CE|" : kind == ReadoutKind::Mosfet ? "|U_DS|"
       : kind == ReadoutKind::OpAmp  ? "U_wy (od V−)"
       : kind == ReadoutKind::Regulator ? "U_wy"
                                        : "Napięcie",
       value(transistor ? std::abs(r.voltage) : r.voltage, 2, "V"));
  line(kind == ReadoutKind::Bjt ? "|I_C|" : kind == ReadoutKind::Mosfet ? "|I_D|"
       : kind == ReadoutKind::OpAmp || kind == ReadoutKind::Regulator ? "I_wy"
                                                                     : "Prąd",
       value(transistor ? std::abs(r.current) : r.current, 3, "A"));
  line("Moc", value(r.power, 2, "W"));
  if (kind == ReadoutKind::Motor) {
    line("Obroty", value(radPerSecToRpm(r.omega), 0, "obr/min"));
    line("Moment", value(r.torque, 3, "N·m"));
  }
  if (r.hasEnergy) {  // źródło: ile energii zostało do pełnego rozładowania
    const double f = r.energyLeftFraction;
    ImGui::TextDisabled("Zapas (przy SEM)");
    ImGui::SameLine(px(110.f));
    ImGui::TextColored(palette::energyColor(energyLevel(f)), "%s",
                       (formatDecimal(f * 100.0, 0) + " % (" + formatDecimal(r.energyLeftJ, 0) + " J)").c_str());
  }
  if (kind == ReadoutKind::Light) line("Jasność", value(r.light * 100.0, 0, "%"));
  if (kind == ReadoutKind::Motor || kind == ReadoutKind::Wire || kind == ReadoutKind::Resistor ||
      kind == ReadoutKind::Light || kind == ReadoutKind::Diode || kind == ReadoutKind::Bjt || kind == ReadoutKind::Mosfet ||
      kind == ReadoutKind::OpAmp || kind == ReadoutKind::Regulator) {
    line("Temp.", value(kelvinToCelsius(r.temperatureK), 1, "°C"));
  }
  if (kind == ReadoutKind::Switch) line("Styk", r.closed ? "zamknięty" : "otwarty");
  if (kind == ReadoutKind::Regulator && !r.closed) ImGui::TextColored(kErrorColor, "przegrzany — wyjście wyłączone");
  if (kind == ReadoutKind::Supply) {  // zasilacz z ograniczeniem prądu: wyłączony to nie spalony
    if (r.broken) ImGui::TextColored(kErrorColor, "wyłączony (przeciążenie)");
    else if (r.limited) ImGui::TextColored(kErrorColor, "ogranicza prąd");
  } else if (r.broken) {
    ImGui::TextColored(kErrorColor, kind == ReadoutKind::Wire        ? "przepalony"
                                    : kind == ReadoutKind::Capacitor ? "uszkodzony"
                                                                     : "spalony");
  }
  if (!description.empty()) {  // opis części z katalogu pod odczytami
    ImGui::Separator();
    drawDescription(description);
  }
  pinoutLine(pinout);
  ImGui::EndTooltip();
}

void drawRadioTooltip(const std::string& title, double absorbedUJ, double criticalUJ, bool broken, std::string_view description) {
  ImGui::BeginTooltip();
  ImGui::TextUnformatted(title.c_str());
  ImGui::Separator();
  line("Energia wejścia", formatDecimal(absorbedUJ, 3) + " / " + formatDecimal(criticalUJ, 3) + " µJ");
  if (broken) ImGui::TextColored(kErrorColor, "spalone");
  else line("Stan", "całe");
  if (!description.empty()) {
    ImGui::Separator();
    drawDescription(description);
  }
  ImGui::EndTooltip();
}

void setScale(float s) { g_scale = s; }
float scale() { return g_scale; }
float leftPanelSpace() { return px(12.f + 300.f + 12.f); }
float rightPanelSpace() { return px(12.f + 360.f + 12.f); }
float controlsBottom() { return g_controlsBottom; }
int pickedSolution() { return g_pickedSolution; }

void drawToasts(const std::vector<ToastLine>& toasts) {
  if (toasts.empty()) return;
  bool alarm = false;
  for (const ToastLine& t : toasts) alarm = alarm || t.alarm;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - px(12.f), vp->WorkPos.y + vp->WorkSize.y - px(12.f)},
                          ImGuiCond_Always, {1.f, 1.f});
  ImGui::SetNextWindowSizeConstraints({px(280.f), 0.f}, {px(520.f), FLT_MAX});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, palette::kModalBg);
  ImGui::PushStyleColor(ImGuiCol_Border, alarm ? palette::kError : palette::kBrass);  // spalenie: obwódka alarmowa
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, px(alarm ? 3.f : 1.f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(18.f), px(14.f)});
  ImGui::Begin("##komunikaty", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
  ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.35f);  // większy tekst niż w panelach
  ImGui::PushTextWrapPos(px(480.f));
  for (const ToastLine& t : toasts) {
    ImGui::PushStyleColor(ImGuiCol_Text, t.alarm ? kErrorColor : palette::kText);
    ImGui::TextUnformatted(t.text.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  ImGui::End();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
}

}  // namespace ui

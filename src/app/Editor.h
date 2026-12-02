// Klasa Editor: narzędzia budowy i stan stawianej części.

#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "game/Level.h"
#include "game/PartCatalog.h"
#include "game/Snap.h"

namespace app {

enum class Tool { Select, Place, Wire, Trace };  // Trace: ścieżka miedziana na płytce PCB

using game::snapToGrid;  // siatka 0,05 m

// Wiersz palety wybierany klawiszem 1-9: elektryczne części zestawu, potem przewód (bez mechaniki).
// Na płytce PCB zamiast przewodu jest ścieżka miedziana.
// Jedno źródło dla panelu i klawiatury, ta sama kolejność i ta sama reguła włączenia.
struct PaletteItem {
  enum class Kind { Part, Wire, Trace };
  Kind kind;
  std::string typeId;  // pusty dla przewodu
  bool enabled = true;
  game::PartGroup group = game::PartGroup::Conduct;  // kategoria w palecie (przewód: Przewodzenie)
};

// Narzędzia budowy. Logika bez SDL i OpenGL; App tłumaczy zdarzenia na wywołania.
// Każda zmiana rozwiązania przechodzi przez game::validate, edytor nie wpuści niepoprawnego stanu.
class Editor {
public:
  Editor(const game::Level&, game::Solution&);

  void selectPartType(std::string_view typeId);  // narzędzie Place
  void selectWireTool();
  void selectTraceTool();  // tylko poziomy z płytką
  // Widoczne wiersze w kolejności grup (jak w panelu): po filtrze i bez zwiniętych grup; klawisze 1-9 liczą po nich.
  std::vector<PaletteItem> paletteItems() const;
  // Wyszukiwarka palety: wszystkie słowa muszą trafić w nazwę, identyfikator albo słowa kluczowe (bez polskich znaków).
  void setSearch(std::string text);
  // Zwinięte grupy (groupId): bez wyszukiwania ich wierszy nie widać, więc klawisze 1-9 ich nie liczą.
  // Podczas wyszukiwania grupy z trafieniami są rozwinięte.
  void setCollapsedGroups(std::set<std::string> ids) { collapsed_ = std::move(ids); }
  // Wszystkie wiersze po filtrze, także w zwiniętych grupach, panel potrzebuje ich do nagłówków.
  std::vector<PaletteItem> paletteRows() const;
  const std::string& search() const { return search_; }
  bool selectPaletteItem(size_t index);  // false: brak wiersza albo wiersz wyłączony
  // Rozmiar piksela ekranu w metrach, złącze (zaznaczanie w pokazach) trafia się z co najmniej kJointPickPixels.
  void setMetersPerPixel(float m) { metersPerPixel_ = m; }
  // widok płytki od spodu (ścieżki); klik trafia wtedy tylko w ścieżki, części się nie stawia.
  void setBottomView(bool bottom) { bottomView_ = bottom; }
  // Warstwa części gracza (0 tył, 1 środek, 2 przód), przez walidację jak każda zmiana.
  bool setPartLayer(int partId, int layer);
  void cancel();                                  // Esc: przerwij przewód / wróć do Select
  void mouseMove(Vec2 world);
  void click(Vec2 world);
  // Tylko zaznaczenie (złącze, część, przewód pod kursorem); nic nie zmienia w rozwiązaniu. Używane w biegu.
  void selectAt(Vec2 world);
  // Zaznaczenie z zewnątrz (bieg: wybór po bieżących pozycjach); czyści pozostałe zaznaczenia.
  void setSelection(std::optional<int> part, std::optional<int> joint) {
    selectedPart_ = part;
    selectedJoint_ = joint;
    selectedWire_.reset();
    selectedTrace_.reset();
  }
  void rotate();                                  // R: duch albo zaznaczona część o 90°
  void deleteSelected();                          // Delete
  void toggleSwitchAt(Vec2 world);
  // Suwaki: parametry nowej części zapamiętywane osobno dla każdego typu; zmiana postawionej
  // części przechodzi przez walidację jak każda inna. Wartości dociskane do kroku i zakresu poziomu.
  const std::map<std::string, double>& placeParams() const;
  std::map<std::string, double> paramsFor(std::string_view typeId) const;  // zapamiętane albo domyślne
  const game::Level& level() const { return level_; }
  void setPlaceParam(std::string_view key, double value);
  void stepPlaceParam(int direction);  // Q / E: pierwszy suwak nowej części (albo przekrój przewodu) o krok
  // Przekrój przewodu: dla nowych przewodów i zmiana już położonego (przez walidację).
  double wireSection() const { return wireSection_; }
  void setWireSection(double mm2);
  bool setWireSectionOf(int wireId, double mm2);
  bool setPartParam(int partId, std::string_view key, double value);
  // Ścieżka PCB: szerokość nowych ścieżek (kTraceWidthsMm) i zmiana położonej (przez walidację).
  double traceWidth() const { return traceWidth_; }
  void setTraceWidth(double mm);
  bool setTraceWidthOf(int traceId, double mm);
  // Otwory rysowanej ścieżki: klik w otwór dokłada odcinek (najpierw poziomo, potem pionowo); klik w nóżkę,
  // koniec innej ścieżki albo drugi raz w ostatni otwór kończy ścieżkę.
  const std::vector<game::Hole>& traceDraft() const { return traceDraft_; }

  Tool tool() const { return tool_; }
  const std::string& placeType() const { return placeType_; }
  std::optional<game::PlacedPart> ghost() const;
  bool ghostValid() const;
  game::SnapKind ghostSnap() const;  // jak duch został przyciągnięty
  const std::vector<Vec2>& wireDraft() const { return wireDraft_; }
  Vec2 cursor() const { return cursor_; }
  std::optional<int> selected() const { return selectedPart_; }
  std::optional<int> selectedWire() const { return selectedWire_; }
  std::optional<int> selectedTrace() const { return selectedTrace_; }
  std::optional<int> selectedJoint() const { return selectedJoint_; }
  const std::vector<std::string>& lastErrors() const { return errors_; }
  int remaining(std::string_view typeId) const;
  double remainingWireM() const;

  std::optional<int> partAt(Vec2 world) const;  // najpierw części gracza, potem poziomu
  std::optional<int> wireAt(Vec2 world) const;
  std::optional<int> traceAt(Vec2 world) const;
  std::optional<int> jointAt(Vec2 world) const;  // najpierw złącza gracza, potem poziomu
  const game::PlacedPart* findPart(int id) const;

private:
  struct TerminalHit {
    int partId, terminal;
    Vec2 pos;
  };
  std::optional<TerminalHit> terminalAt(Vec2 world) const;
  // Zastosuj zmianę, jeśli nie dodaje nowych błędów walidacji; inaczej przywróć i zapamiętaj błędy.
  bool tryCommit(const game::Solution& candidate);
  game::Snap ghostSnapAt(const game::PlacedPart&) const;
  void clickWire(Vec2 world);
  void clickTrace(Vec2 world);
  int nextPartId() const;
  int nextWireId() const;
  int nextTraceId() const;

  const game::Level& level_;
  game::Solution& solution_;
  Tool tool_ = Tool::Select;
  bool bottomView_ = false;
  std::string placeType_;
  std::map<std::string, std::map<std::string, double>> placeParams_;  // typ -> klucz -> wartość
  int ghostRotation_ = 0;
  double wireSection_ = 0.5;  // mm²
  Vec2 cursor_{};
  std::vector<Vec2> wireDraft_;
  std::optional<TerminalHit> wireStart_;
  std::vector<game::Hole> traceDraft_;
  double traceWidth_ = 1.0;  // mm
  std::optional<int> selectedPart_, selectedWire_, selectedJoint_, selectedTrace_;
  float metersPerPixel_ = 0.f;
  std::vector<std::string> errors_;
  std::string search_;
  std::set<std::string> collapsed_;
};

}  // namespace app

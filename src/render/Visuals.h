// Efekty wizualne niezależne od ImGui.

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "core/Units.h"
#include "core/Vec2.h"
#include "game/Level.h"
#include "game/PartCatalog.h"
#include "render/Renderer2D.h"

namespace render {

// Kolory naprężenia, jedyne źródło (render nie zna ImGui, interfejs ich nie używa). Jasny neutralny odcina się
// i od ciemnego tła, i od ciemnego sworznia; rampa idzie przez żółć do nasyconej czerwieni.
inline constexpr Color kStressNeutral{200, 205, 212};
inline constexpr Color kStressYellow{250, 205, 50};
inline constexpr Color kStressRed{230, 50, 40};
inline constexpr float kStressYellowAt = 0.4f;  // t, przy którym rampa jest żółta (r = 16 %)
// Kolor dla stosunku siły do limitu r: skala pierwiastkowa t = √r (małe obciążenia też widać);
// t = 0 neutralny, t = 0,4 (r = 16 %) żółty, t ≥ 1 (r ≥ 100 %) czerwień, pomiędzy liniowo.
Color stressColor(float forceOverLimit);
// Promień łuku strzałki momentu silnika (m): rośnie z logarytmem momentu; wspólny dla rysowania i podpowiedzi.
float torqueArrowRadius(double newtonMeters);
// Kolor części (belki) pod obciążeniem: kolor bazowy przechodzi w stressColor z wagą min(1, 1,5·√r).
// Metryka widoczności: odległość euklidesowa w RGB.
Color stressTint(Color base, float forceOverLimit);
// przegrzana część, dymi, zanim się spali (silnik od 100 °C, rezystor od 150 °C; jego granica to 200 °C).
// kadr miniatury, na płytce części z marginesem 3 oczek (płytka pusta dookoła nie zajmuje karty), poza nią
// granice poziomu.
game::Zone thumbnailFrame(const game::Level&, const game::Solution*);
// Przegrzanie części 0-1: 0 do 80 °C, 1 przy 200 °C, o tyle część czerwienieje.
float heatAmount(double temperatureK);

// Geometria i efekty czysto wizualne, bez OpenGL. Nie wpływają na symulację.

// Łamana przewodu z lekkim ugięciem: każdy odcinek zwisa o ułamek długości, tym mniej, im bardziej
// jest pionowy. `steps` punktów pośrednich na odcinek; końce odcinków (zaciski, załamania) bez zmian.
std::vector<Vec2> sagPath(const std::vector<Vec2>& path, int steps);

// Kropki „płynącego prądu” wzdłuż łamanej: odstęp stały, przesunięcie rośnie z czasem symulacji
// proporcjonalnie do prądu (znak = kierunek: dodatni od pierwszego punktu do ostatniego).
std::vector<Vec2> flowDots(const std::vector<Vec2>& path, double timeS, double currentA);

// Faza zębów (rad) każdego koła zębatego, tak aby w zazębieniu ząb jednego koła trafiał w lukę
// drugiego. Kąt rysowania koła = kąt osi + faza. Koła bez zazębienia: faza 0.
std::map<int, float> gearPhases(const std::vector<const game::PlacedPart*>& parts);

// Tło menu w stylu low-poly: prostokąt pocięty na trójkąty z przesuniętych węzłów siatki. Każdy węzeł ma
// wysokość, która powoli faluje w czasie; `shade` ∈ [−1, 1] to oświetlenie trójkąta z jego normalnej.
struct Facet {
  Vec2 a, b, c;
  float shade;
};
std::vector<Facet> lowPolyField(Vec2 min, Vec2 max, float cell, uint32_t seed, double timeS);

// poza płytką części elektryczne rysują się tyle razy większe (tylko obraz: fizyka i zaciski bez zmian);
// znak „✕” spalenia rośnie razem z nimi.
inline constexpr float kSpacePartScale = 1.3f;
// Czy część poza płytką rysuje się w powiększeniu kSpacePartScale. Nie: krańcówka (czujnik w skali fizyki) i kawałki
// stali spawarki (powiększone nachodziły na siebie, choć w symulacji tylko się stykają).
bool drawsInflatedOffBoard(const game::PartType&);

// komunikat w rogu po spaleniu części, np. „Spaliła się: Dioda LED”.
std::string burnToast(std::string_view partName);

}  // namespace render

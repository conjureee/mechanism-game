# Styl kodu — Mechanizm

Zasady, których trzyma się cały kod w `src/`. C++20, MSVC `/W4 /permissive-`, build przez CMake.

## Nagłówek pliku

Każdy plik `.h` / `.cpp` zaczyna się jedną linią:

```cpp
// <co jest w pliku, jednym zdaniem>.
```

Potem pusta linia, potem `#pragma once` (nagłówki) albo `#include` własnego nagłówka (pliki `.cpp`).
Dłuższy opis — w komentarzu przy klasie lub funkcji, nie w nagłówku pliku.

## Kolejność `#include`

1. własny nagłówek (`.cpp`),
2. biblioteki zewnętrzne (`<SDL3/…>`, `<imgui.h>`, `<Jolt/…>`, `<nlohmann/json.hpp>`),
3. biblioteka standardowa (`<vector>`, `<string>` …),
4. nagłówki projektu (`"sim/…"`, `"game/…"`), zawsze ścieżką od `src/`.

Grupy oddzielone pustą linią, alfabetycznie w grupie.

## Nazwy

| Co | Zapis | Przykład |
|---|---|---|
| Typ (class, struct, enum class) | PascalCase | `CurrentLimitedSource`, `GoalTracker` |
| Funkcja, metoda | camelCase | `solveNonlinear()`, `partBox()` |
| Zmienna lokalna, parametr | camelCase | `freeWidth`, `pitch` |
| Pole prywatne klasy | camelCase + `_` | `components_`, `topoNodes_` |
| Pole publiczne struktury | camelCase bez `_` | `maxTempK`, `holdSeconds` |
| Stała w przestrzeni nazw / klasie | `k` + PascalCase | `kStepDt`, `kCircuitSubsteps` |
| Wartość `enum class` | PascalCase | `Tool::Wire`, `SimSpeed::Fast` |
| Przestrzeń nazw | małe litery | `sim`, `game`, `render`, `ui`, `app` |
| Przestrzeń wewnętrzna | `detail` / `scene` / `panel` | `app::detail` |
| Plik | PascalCase jak główny typ | `PhysicsWorld.cpp` |

Jednostki SI w nazwie, gdy nie są oczywiste: `maxTempK`, `holdSeconds`, `widthMm`.

## Komentarze

Po polsku, zwykłym językiem, bez długich myślników. Komentarz mówi *dlaczego* (fizyka, wzór, uproszczenie modelu),
nie powtarza tego, co widać w kodzie.

## Układ katalogów

| Katalog | Rola | Zależy od |
|---|---|---|
| `core/` | wektory, jednostki, formatowanie | nic |
| `sim/` | fizyka: obwód, mechanika, ciepło | `core`, Jolt |
| `game/` | poziomy, części, cele, postęp | `sim`, `core`, JSON |
| `render/` | OpenGL, shadery, rysowanie sceny | `game`, `sim`, `core` |
| `ui/` | panele i ekrany ImGui | `game`, `render`, `core` |
| `app/` | okno, pętla, wejście, edytor | wszystko |

`sim/` nie zna `game/`, `render/` ani `ui/`.

# Mechanizm

[English](README.md) | **Polski**

Gra o elektryce i elektronice. Stawiasz prawdziwe części na płytce (rezystory, diody, tranzystory,
kondensatory, przekaźniki, transformator…), łączysz je ścieżkami albo przewodami i włączasz zasilanie.
O wyniku decyduje symulacja fizyki: prądy, napięcia i temperatury liczone tak jak w rzeczywistości.
Za mocno obciążona część robi się czerwona, a w końcu się pali.

## Co jest w grze

- **Graj**: 4 poziomy, od zabezpieczenia diody LED do przetwornicy 12 V → 24 V. Za ukończenie od 1 do 3 gwiazdek.
  Po nieudanej próbie są podpowiedzi i przykładowe rozwiązanie.
- **Sandbox**: swobodna budowa na dużej płytce albo w pustej przestrzeni, wszystkie części bez limitów.
- **Poradnik**: karta każdej części z opisem, wzorem i małym działającym obwodem z suwakiem.
- **Pokazy**: gotowe sceny do obejrzenia.

## Sterowanie

| Co | Jak |
|---|---|
| wybór części | klik w palecie po lewej albo klawisze 1–9 |
| postawienie części | klik na płytce (podgląd pokazuje, gdzie stanie) |
| obrót | R |
| zmiana wartości stawianej części | Q / E |
| usunięcie zaznaczonej części | Delete |
| szukanie części | Ctrl+F |
| widok płytki od spodu | Tab |
| uruchom / zatrzymaj | Spacja |
| przesuwanie i przybliżanie | prawy przycisk myszy, kółko |
| dopasowanie widoku | Home |
| pełny ekran / okno | F11 |
| anuluj, menu | Esc |

## Budowanie

Potrzebne: Windows, Visual Studio 2022 (C++), CMake 3.25 lub nowszy i git.
Biblioteki pobierają się same przy pierwszej konfiguracji.

```
cmake --preset vs
cmake --build build/vs --config Release
build/vs/Release/mechanizm.exe
```

Od razu do wybranego poziomu:

```
build/vs/Release/mechanizm.exe --level assets/levels/02_diode.json
```

Projekt można też otworzyć i zbudować w CLion z dołączonym kompilatorem MinGW.

## Jak to działa

1. **Płytka → węzły.** Połączone kawałki miedzi tworzą jeden węzeł o jednym napięciu.
2. **Części → równania.** Każda część to reguła między węzłami (np. prawo Ohma). Z praw Kirchhoffa
   powstaje układ równań `G · V = I`, rozwiązywany metodą Gaussa (analiza węzłowa, jak w SPICE).
3. **Diody i tranzystory** są nieliniowe, więc działa tu metoda Newtona: zgadnij napięcia, przybliż styczną, popraw.
4. **Czas** płynie krokami 1/240 s, a obwód jest liczony w podkrokach 1/960 s. Kondensatory i cewki używają niejawnej metody Eulera.
5. **Ciepło.** Każda część ma pojemność cieplną i chłodzi się do otoczenia. Za gorąca się psuje.
6. **Ocena.** Cel poziomu (np. „żarówka świeci 3 s”) jest sprawdzany w trakcie. W części poziomów układ przechodzi
   potem jeszcze warianty (inne warunki), żeby nie dało się wygrać przypadkiem.

## Kod

C++20, CMake. Biblioteki: SDL3 (okno i wejście), OpenGL 3.3 (grafika, własne shadery), Dear ImGui (interfejs),
Jolt Physics (mechanika), nlohmann/json (pliki poziomów).

```
src/core    wektory, jednostki
src/sim     fizyka: obwód, ciepło, magnetyzm, mechanika
src/game    poziomy, części, cele, gwiazdki, zapis postępu
src/render  rysowanie sceny
src/ui      panele i ekrany
src/app     okno, pętla gry, edytor
assets      poziomy, rozwiązania i pokazy (JSON)
```

Każda warstwa korzysta tylko z tych pod sobą. Zasady pisania kodu: [`docs/STYL-KODU.md`](docs/STYL-KODU.md).
Wzory fizyczne w kodzie są oznaczone komentarzem `WZÓR:`.
Postęp gracza zapisuje się w `%APPDATA%\Mechanizm`.

## Autorzy

Maksym Demchenko, Eryk Gomółka, Michał Wietrzyński

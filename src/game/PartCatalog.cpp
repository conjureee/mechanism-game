// Katalog części: parametry, ceny, wygląd, wyszukiwanie.

#include "game/PartCatalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "core/Format.h"
#include "core/Units.h"
#include "sim/world/Magnetics.h"

namespace game {

namespace {

struct LegacyType {
  std::string_view id, type, param;
  double value;
};
constexpr LegacyType kLegacy[] = {
    {"gear_z10", "gear", "teeth", 10.0},
    {"gear_z30", "gear", "teeth", 30.0},
    {"battery_12v", "battery", "voltage", 12.0},
    {"wheel_rubber_r10", "wheel", "radius", 0.10},
};

// Szereg E12 od 1 Ω do 100 kΩ.
std::vector<double> e12() {
  constexpr double kBase[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
  std::vector<double> values;
  for (double decade = 1.0; decade < 1e5; decade *= 10.0) {
    for (double b : kBase) values.push_back(std::round(b * decade * 10.0) / 10.0);
  }
  values.push_back(1e5);
  return values;
}

struct PartInfo {
  std::string_view id;
  PartGroup group;
  std::string_view description;
  std::vector<std::string_view> keywords;
};

// Grupy, opisy i słowa kluczowe części elektrycznych. Opisy zgodne z modelami z sim/world (patrz Components.h).
const std::vector<PartInfo>& partInfo() {
  static const std::vector<PartInfo> info = {
      {"battery", PartGroup::Power,
       "Akumulator o napięciu 3–12 V co 3 V i małej pojemności 0,05–0,3 Ah. Wraz z rozładowaniem jego napięcie "
       "maleje, a przy zapasie poniżej 2 % przestaje dawać prąd. Zapas energii liczy się przy SEM, a przy dużym prądzie "
       "część przepada na oporze wewnętrznym, który rośnie z napięciem.",
       {"bateria", "zasilanie", "zrodlo", "ogniwo", "napiecie", "akumulator", "pojemnosc"}},
      {"cell_aa", PartGroup::Power,
       "Ogniwo AA daje 1,5 V przy oporze wewnętrznym 0,15 Ω i ma pojemność 0,5 Ah. Połącz ogniwa szeregowo, żeby dodać "
       "napięcia, albo równolegle, żeby podzielić prąd. Zapas energii liczy się przy SEM ogniwa, a przy dużym prądzie część "
       "przepada na oporze wewnętrznym; poniżej 2 % zapasu ogniwo przestaje dawać prąd.",
       {"ogniwo", "bateria", "paluszek", "aa", "zasilanie", "napiecie"}},
      {"cell_holder_6aa", PartGroup::Power,
       "Koszyk sześciu ogniw AA połączonych szeregowo daje 9 V przy oporze wewnętrznym 0,9 Ω i ma pojemność 0,5 Ah. "
       "To zwykłe ogniwa, nie akumulatory: nie wolno ich ładować, więc prąd z innego źródła nie może do nich wpływać.",
       {"koszyk", "ogniwa", "bateria", "aa", "zasilanie", "rezerwowe", "9v"}},
      {"regulator_7805", PartGroup::Power,
       "Stabilizator 7805 daje na wyjściu OUT stałe 5 V względem GND. Napięcie na wejściu IN musi być co najmniej o 2 V "
       "wyższe, czyli od 7 V w górę. Przy mocy strat powyżej 2 W zabezpieczenie termiczne wyłącza wyjście.",
       {"stabilizator", "zasilanie", "5v", "napiecie", "liniowy"}},
      {"switch", PartGroup::Conduct,
       "Przełącznik z dwoma zaciskami zwiera albo rozwiera obwód. Przestawiasz go kliknięciem na postawionej części, "
       "także w trakcie biegu.",
       {"wylacznik", "przelacznik", "klawisz", "przycisk"}},
      {"ac_source", PartGroup::Power,
       "Źródło napięcia przemiennego, jak uzwojenie transformatora: sinusoida o amplitudzie 3–24 V i częstotliwości "
       "10–100 Hz za oporem 0,5 Ω. Biegun ~1 jest dodatni w pierwszej połówce okresu. Prąd stały dostaniesz z niego "
       "dopiero przez mostek prostowniczy i kondensator.",
       {"zasilacz", "transformator", "siec", "przemienne", "ac", "sinus", "zmienne", "50 hz"}},
      {"supply_12v_dc", PartGroup::Power,
       "Zasilacz 12 V DC podłączony do listwy zaciskowej na krawędzi płytki daje stałe 12 V przy oporze wewnętrznym "
       "0,1 Ω. Ogranicza prąd do 2 A: przy większym obciążeniu napięcie spada, a prąd nie rośnie. Jeśli stoi na tym "
       "limicie dłużej niż 0,25 s, wyłącza się i do końca próby już nie wraca, a nic się przy tym nie pali.",
       {"zasilacz", "zlacze", "listwa", "12v", "dc", "napiecie", "stale", "adapter"}},
      {"transformer_9v_ac", PartGroup::Power,
       "Transformator 9 V AC na krawędzi płytki daje napięcie przemienne 9 V skuteczne (amplituda 12,7 V) przy 50 Hz, "
       "za uzwojeniem o oporze 1 Ω. Prąd stały dostaniesz z niego dopiero przez mostek prostowniczy i kondensator. "
       "Przeciążony grzeje się, a po osiągnięciu 120 °C uzwojenie przepala się i transformator przestaje działać.",
       {"transformator", "zlacze", "listwa", "9v", "ac", "siec", "przemienne", "sinus", "50 hz"}},
      {"push_button", PartGroup::Conduct,
       "Przycisk zwiera obwód tylko wtedy, gdy jest wciśnięty — puszczony sam się rozwiera. W trakcie biegu wciskasz go, "
       "przytrzymując lewy przycisk myszy; poziom też może go wcisnąć w ustalonych chwilach. Styki znoszą prąd "
       "znamionowy (1 A, sygnałowy tylko 0,05 A) — większy prąd je wypala.",
       {"przycisk", "guzik", "klawisz", "wylacznik", "chwilowy", "monostabilny"}},
      {"fuse", PartGroup::Conduct,
       "Bezpiecznik topikowy od 0,5 do 30 A chroni obwód przed zwarciem. Prąd znamionowy przepuszcza bez końca, "
       "a dwukrotnie większy topi wkładkę w niecałą sekundę. Przepalony zostaje otwarty, aż go wymienisz.",
       {"bezpiecznik", "zabezpieczenie", "zwarcie", "topik", "wkladka", "amper"}},
      {"jumper", PartGroup::Conduct,
       "Zworka to kawałek drutu nad płytką: łączy dwa otwory odległe o cztery oczka i przechodzi nad ścieżkami między "
       "nimi. Tylko tak ścieżka może skrzyżować inną ścieżkę. Jej opór jest praktycznie zerowy.",
       {"zworka", "mostek", "drut", "skrzyzowanie", "plytka", "pcb"}},
      {"limit_switch", PartGroup::Conduct,
       "Krańcówka zmienia stan, gdy coś znajdzie się w jej obszarze czujnika. Może być NO (zwiera, gdy wciśnięta) albo "
       "NC (rozwiera, gdy wciśnięta).",
       {"czujnik", "krancowka", "przycisk", "wylacznik"}},
      {"contactor_12v", PartGroup::Conduct,
       "Stycznik 12 V działa jak elektromagnes rozrusznika: cewka L+/L− ma 4 Ω (3 A przy 12 V), zadziała od 2 A i puści "
       "poniżej 0,8 A. Styk A–B zwiera po 20 ms i znosi 200 A — przełączy prąd spawania, którego zwykły przekaźnik nie "
       "wytrzyma.",
       {"stycznik", "rozrusznik", "elektromagnes", "przekaznik", "duzy prad", "styk"}},
      {"relay", PartGroup::Conduct,
       "Przekaźnik 12 V: prąd w cewce L+/L− przełącza styk z COM na NO, a bez prądu COM łączy się z NC. Cewka ma 120 Ω "
       "(100 mA przy 12 V), zadziała od 70 mA i puści poniżej 30 mA. Przełącza w około 10 ms, a styki "
       "znoszą 10 A — większy prąd je wypala.",
       {"cewka", "styk", "przelacznik", "wylacznik"}},
      {"resistor", PartGroup::Passive,
       "Rezystor ogranicza prąd zgodnie z prawem Ohma. Wartość wybierasz z szeregu E12 od 1 Ω do 100 kΩ. To element "
       "0,25 W: przy większej mocy nagrzewa się i przepala.",
       {"opornik", "opor", "rezystancja", "ohm"}},
      {"capacitor", PartGroup::Passive,
       "Kondensator elektrolityczny 16 V o pojemności od 1 do 4700 µF gromadzi ładunek i wygładza napięcie. Ma opór "
       "szeregowy 0,1 Ω. Zniszczy go napięcie powyżej 1,25 wartości znamionowej albo odwrócona polaryzacja.",
       {"pojemnosc", "elektrolit", "filtr", "farad"}},
      {"inductor", PartGroup::Passive,
       "Cewka o indukcyjności 1–100 mH magazynuje energię w polu magnetycznym (½·L·I²) i hamuje zmiany prądu. Uzwojenie "
       "ma opór 0,2 Ω i 0,02 Ω na każdy mH. Gdy przerwiesz płynący przez nią prąd, na zaciskach skacze wysokie napięcie.",
       {"cewka", "indukcyjnosc", "dlawik", "henr", "zwojnica", "pole magnetyczne"}},
      {"transformer", PartGroup::Passive,
       "Transformator to dwa uzwojenia na wspólnym rdzeniu: pierwotne P1–P2 i wtórne W1–W2, sprzężone w 98 %. "
       "Napięcie wtórnego jest n razy większe od pierwotnego (przekładnia 1:1, 1:2 albo 1:2,5), ale tylko gdy prąd "
       "w pierwotnym się zmienia, najlepiej 50–100 razy na sekundę. Prąd stały nie przejdzie na wtórne: płynie wtedy "
       "przez samo uzwojenie o oporze 0,3 Ω, które go prawie nie ogranicza.",
       {"transformator", "uzwojenie", "rdzen", "przekladnia", "cewki sprzezone", "przetwornica", "falownik"}},
      {"bridge_rectifier", PartGroup::Semis,
       "Mostek prostowniczy to cztery diody 1N4007 w jednej obudowie. Napięcie przemienne podane na nóżki ~ zamienia na "
       "jednokierunkowe na + i −, tracąc po drodze dwa spadki diody (ok. 1,5 V).",
       {"mostek", "prostownik", "graetz", "dioda", "1n4007", "prostowanie"}},
      {"diode_1n4007", PartGroup::Semis,
       "Dioda prostownicza przewodzi od anody A do katody K, a w przeciwnym kierunku blokuje prąd. Spadek napięcia "
       "wynosi 0,6–0,9 V przy prądach od kilkunastu miliamperów do 1 A. Zbyt duża moc strat przegrzewa i przepala złącze.",
       {"dioda", "prostownik", "1n4007", "prostownicza"}},
      {"zener_5v1", PartGroup::Semis,
       "Dioda Zenera 5,1 V w kierunku przewodzenia zachowuje się jak zwykła dioda. W kierunku zaporowym zaczyna "
       "przewodzić powyżej 5,1 V i utrzymuje to napięcie. Moc strat nie może przekraczać 0,5 W.",
       {"dioda", "stabilizacja", "ogranicznik", "napiecie odniesienia"}},
      {"npn_bc547", PartGroup::Semis,
       "Tranzystor bipolarny NPN ze wzmocnieniem prądowym β = 100. Mały prąd bazy B (przy około 0,6 V względem emitera E) "
       "steruje dużym prądem kolektora C. Moc strat do 0,6 W, potem się przegrzewa.",
       {"tranzystor", "bipolarny", "npn", "bc547", "wzmacniacz", "klucz"}},
      {"pnp_bc557", PartGroup::Semis,
       "Tranzystor bipolarny PNP ze wzmocnieniem prądowym β = 100, działa jak NPN z odwróconymi biegunami. Przewodzi, "
       "gdy napięcie bazy B jest o około 0,6 V niższe niż emitera E. Moc strat do 0,6 W.",
       {"tranzystor", "bipolarny", "pnp", "bc557", "wzmacniacz", "klucz"}},
      {"nmos_irlz44", PartGroup::Semis,
       "Tranzystor MOSFET z kanałem N o napięciu progowym 2 V. Bramka G nie pobiera prądu, a przy U_GS = 5 V opór "
       "kanału D–S wynosi 0,05 Ω. Dobrze nadaje się do przełączania większych prądów, moc strat do 1,5 W.",
       {"tranzystor", "mosfet", "polowy", "nmos", "irlz44", "klucz"}},
      {"pmos_irf9540", PartGroup::Semis,
       "Tranzystor MOSFET z kanałem P o napięciu progowym 2 V (liczonym jako wartość bezwzględna). Włącza się, gdy "
       "bramka G jest co najmniej o 2 V niżej niż źródło S, a opór kanału przy 5 V wynosi 0,2 Ω. Moc strat do 1,5 W.",
       {"tranzystor", "mosfet", "polowy", "pmos", "irf9540", "klucz"}},
      {"opamp_lm358", PartGroup::Ics,
       "Wzmacniacz operacyjny wzmacnia różnicę napięć wejść + i − około 100 000 razy, a wyjście zatrzymuje się 1,5 V od "
       "szyn zasilania. Potrzebuje zasilania na V+ i V−, a z ujemnym sprzężeniem zwrotnym daje ustalone wzmocnienie. "
       "Opór wyjścia wynosi 75 Ω.",
       {"wzmacniacz", "operacyjny", "lm358", "opamp", "uklad scalony"}},
      {"comparator_lm393", PartGroup::Ics,
       "Komparator porównuje napięcia wejść + i −: wyjście idzie do szyny górnej, gdy + jest wyższy, a do dolnej, gdy "
       "niższy. Histereza 50 mV chroni wyjście przed drganiem przy wolnych zmianach. Potrzebuje zasilania na V+ i V−.",
       {"porownywacz", "lm393", "prog", "uklad scalony"}},
      {"lamp", PartGroup::Outputs,
       "Żarówka z włóknem wolframowym na 12 albo 24 V o mocy 3, 5 albo 10 W. Opór rośnie z temperaturą włókna, więc zimna "
       "pobiera większy prąd niż rozgrzana. Przy zbyt wysokim napięciu włókno się przepala.",
       {"swiatlo", "oswietlenie", "lampa", "wolfram"}},
      {"led", PartGroup::Outputs,
       "Czerwona dioda LED świeci, gdy prąd płynie od anody A do katody K, a jasność rośnie z prądem (pełna przy 20 mA). "
       "Spadek napięcia wynosi około 2 V. Bez rezystora szeregowego szybko się przepala.",
       {"dioda", "swiatlo", "swiecaca", "kontrolka"}},
      {"gearmotor_12v_300", PartGroup::Outputs,
       "Silnik prądu stałego 12 V z przekładnią: 300 obr/min bez obciążenia i prąd rozruchowy 2 A. Daje duży moment "
       "przy małej prędkości. Powyżej 120 °C uzwojenie się przepala.",
       {"silnik", "motoreduktor", "przekladnia", "naped"}},
      {"motor_dc", PartGroup::Outputs,
       "Silnik prądu stałego 12 V jako odbiornik: bez obciążenia kręci się z 3000 obr/min przy 12 V, a prędkość rośnie "
       "proporcjonalnie do napięcia. Im bardziej jest hamowany, tym więcej prądu pobiera, do 2 A w zatrzymaniu. "
       "Zablokowany albo przeciążony nagrzewa się i powyżej 120 °C uzwojenie się przepala.",
       {"silnik", "naped", "wirnik"}},
  };
  return info;
}

void applyPartInfo(std::vector<PartType>& parts) {
  for (const PartInfo& i : partInfo()) {
    const auto it = std::find_if(parts.begin(), parts.end(), [&](const PartType& p) { return p.id == i.id; });
    if (it == parts.end()) continue;
    it->group = i.group;
    it->description = i.description;
    it->keywords = i.keywords;
  }
  // bez mechaniki krańcówka nie ma co wykrywać, a motoreduktor ma sens tylko na maszynie (zostają w pokazach)
  for (PartType& p : parts) {
    p.inPalette = p.id != "supply_12v_dc" && p.id != "transformer_9v_ac" && p.id != "cell_holder_6aa" && p.id != "limit_switch" &&
                  p.id != "gearmotor_12v_300" && p.id != "weld_pieces" && p.id != "emp_coil" && p.id != "radio";
  }
}

// obudowy części na płytce. Oczko 2,54 mm; wymiary korpusów jak w kartach katalogowych (w zaokrągleniu).
void applyPackages(std::vector<PartType>& parts) {
  constexpr float kPitch = 0.00254f;
  using S = PackageStyle;
  const auto block = [&](std::string_view pinout) {  // listwa zaciskowa 2-pin, raster 5,08 mm
    return Package{"listwa zaciskowa 2-pin", {{0, 0}, {2, 0}}, {}, S::TerminalBlock, {kPitch, 0.f}, {5.0e-3f, 3.8e-3f}, pinout};
  };
  const auto to92 = Package{"TO-92", {{-1, 0}, {0, 0}, {1, 0}}, {}, S::To92, {0.f, 0.4e-3f}, {2.4e-3f, 1.9e-3f},
                            "patrząc od strony napisu: C, B, E"};
  const auto to220 = [&](std::string_view pinout) {
    return Package{"TO-220", {{-1, 0}, {0, 0}, {1, 0}}, {}, S::To220, {0.f, 1.0e-3f}, {5.1e-3f, 2.3e-3f}, pinout};
  };
  // DIP-8: nóżki 1-4 w dolnym rzędzie od lewej, 5-8 w górnym od prawej, rzędy co 3 oczka (7,62 mm); wcięcie przy 1.
  // Zaciski +, −, out, V+, V−: 1 WY, 2 −, 3 +, 4 V−, 8 V+; nóżki 5-7 (drugi układ) wolne.
  const auto dip8 = Package{"DIP-8", {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {3, 3}, {2, 3}, {1, 3}, {0, 3}},
                            {2, 1, 0, 4, -1, -1, -1, 3}, S::Dip8, {1.5f * kPitch, 1.5f * kPitch}, {4.9e-3f, 3.2e-3f},
                            "1 wyjście, 2 wejście −, 3 wejście +, 4 V− (masa), 8 V+; 5–7 wolne"};
  const std::pair<std::string_view, Package> table[] = {
      {"resistor", {"osiowa, rozstaw 10,16 mm", {{-2, 0}, {2, 0}}, {}, S::Axial, {}, {3.2e-3f, 1.2e-3f},
                    "dowolny kierunek; wartość w paskach kodu barwnego"}},
      {"inductor", {"osiowa, rozstaw 10,16 mm", {{-2, 0}, {2, 0}}, {}, S::Axial, {}, {3.6e-3f, 1.9e-3f}, "dowolny kierunek"}},
      {"diode_1n4007", {"DO-41, rozstaw 10,16 mm", {{-2, 0}, {2, 0}}, {}, S::DiodeAxial, {}, {2.6e-3f, 1.35e-3f},
                        "A, K — pasek przy katodzie"}},
      {"zener_5v1", {"DO-35, rozstaw 10,16 mm", {{-2, 0}, {2, 0}}, {}, S::DiodeAxial, {}, {1.9e-3f, 0.95e-3f},
                     "A, K — pasek przy katodzie"}},
      {"capacitor", {"radialna, rozstaw 5,08 mm", {{0, 0}, {2, 0}}, {}, S::Electrolytic, {kPitch, 0.f}, {5.0e-3f, 5.0e-3f},
                     "+, − — pas „−” na obudowie po stronie minusa"}},
      {"led", {"LED 5 mm, rozstaw 2,54 mm", {{0, 0}, {1, 0}}, {}, S::Led, {0.5f * kPitch, 0.f}, {2.9e-3f, 2.9e-3f},
               "A, K — dłuższa nóżka to anoda, ścięcie obudowy przy katodzie"}},
      {"npn_bc547", to92},
      {"pnp_bc557", to92},
      {"nmos_irlz44", to220("patrząc od strony napisu: G, D, S")},
      {"pmos_irf9540", to220("patrząc od strony napisu: G, D, S")},
      {"regulator_7805", to220("patrząc od strony napisu: WE, MASA, WY")},
      {"opamp_lm358", dip8},
      {"comparator_lm393", dip8},
      // rdzeń EI30 w karkasie: pierwotne z lewej, wtórne z prawej, rzędy nóżek co 25,4 mm
      {"transformer", {"EI30, 4 nóżki", {{-5, -2}, {-5, 2}, {5, -2}, {5, 2}}, {}, S::Transformer, {}, {14.5e-3f, 12.5e-3f},
                       "P1, P2 z lewej (pierwotne), W1, W2 z prawej (wtórne)"}},
      {"bridge_rectifier", {"mostek 4-pin w linii", {{-3, 0}, {-1, 0}, {1, 0}, {3, 0}}, {}, S::Bridge, {},
                            {7.6e-3f, 2.4e-3f}, "~, +, −, ~ (oznaczenia na obudowie)"}},
      // stycznik na płytce, cewka po lewej, styk mocy po prawej (karta poradnika i podpowiedź nóżek)
      {"contactor_12v", {"stycznik 4-pin", {{-4, -2}, {-2, -2}, {2, -2}, {4, -2}}, {}, S::Relay, {0.f, kPitch},
                         {12.0e-3f, 8.0e-3f}, "cewka L+ i L− po lewej, styk mocy A i B po prawej"}},
      {"relay", {"przekaźnik płytkowy 5-pin", {{-2, 2}, {-2, -2}, {-3, 0}, {3, -2}, {3, 2}}, {}, S::Relay, {},
                 {9.5e-3f, 7.7e-3f}, "cewka L+ i L− przy COM; na drugim końcu NO (dół) i NC (góra)"}},
      {"push_button", {"tact switch 6×6 mm", {{0, 0}, {3, 0}, {0, 2}, {3, 2}}, {0, 0, 1, 1}, S::Tact,
                       {1.5f * kPitch, kPitch}, {3.0e-3f, 3.0e-3f}, "4 nóżki, parami zwarte wzdłuż dłuższego boku; wciśnięcie łączy pary"}},
      {"fuse", {"gniazdo bezpiecznika 5×20 mm", {{-4, 0}, {4, 0}}, {}, S::FuseHolder, {}, {11.0e-3f, 4.2e-3f},
                "dowolny kierunek; wkładka 5×20 mm w gnieździe"}},
      {"switch", {"przełącznik suwakowy", {{-1, 0}, {0, 0}, {1, 0}}, {0, 1, -1}, S::Slide, {}, {4.3e-3f, 1.8e-3f},
                  "A, B (środkowa); trzecia nóżka wolna"}},
      {"jumper", {"zworka, rozstaw 10,16 mm", {{-2, 0}, {2, 0}}, {}, S::Jumper, {}, {5.1e-3f, 0.4e-3f}, "goły drut nad ścieżkami"}},
      {"lamp", {"oprawka żarówki", {{-2, 0}, {2, 0}}, {}, S::LampSocket, {}, {5.5e-3f, 5.5e-3f}, "dowolny kierunek"}},
      {"battery", block("+, − — przewody z akumulatora")},
      {"cell_aa", block("+, − — przewody z koszyka ogniw")},
      {"cell_holder_6aa", block("+, − — przewody z koszyka sześciu ogniw")},
      {"ac_source", block("~, ~ — przewody z transformatora")},
      {"supply_12v_dc", block("+, − — przewody z zasilacza 12 V")},
      {"transformer_9v_ac", block("~, ~ — przewody z transformatora 9 V")},
      {"gearmotor_12v_300", block("+, − — przewody silnika")},
      // mały silnik w puszce (typ 130: 20 mm średnicy, 25 mm długości) widziany z boku; blaszki + i − od tyłu
      {"motor_dc", {"silnik w puszce, 2 blaszki", {{0, 0}, {2, 0}}, {}, S::MotorCan, {kPitch, 5.5f * kPitch},
                    {10.0e-3f, 13.0e-3f}, "+, − — blaszki z tyłu puszki (znak + na pokrywie)"}},
      {"limit_switch", block("A, B — przewody krańcówki")},
  };
  for (const auto& [id, pkg] : table) {
    const auto it = std::find_if(parts.begin(), parts.end(), [&](const PartType& p) { return p.id == id; });
    if (it != parts.end()) it->package = pkg;
  }
}

std::vector<PartType> buildCatalog() {
  using sim::MaterialId;
  std::vector<PartType> parts;

  PartType battery{"battery", "Akumulator", PartCategory::Electric, false,
                   {{"+", {-0.05f, 0.04f}}, {"−", {0.05f, 0.04f}}}, {0.08f, 0.04f}, 0.0};
  battery.kind = PartKind::Battery;
  battery.params = {{"voltage", "Napięcie", "V", 3.0, 12.0, 3.0, 12.0, 0},
                    {"capacity", "Pojemność", "Ah", 0.05, 0.3, 0.05, 0.3, 2}};
  parts.push_back(battery);

  // Ogniwo AA: 1,5 V, R_w 0,15 Ω, 0,5 Ah; wyższe napięcie z ogniw w szeregu
  PartType cellAa{"cell_aa", "Ogniwo AA", PartCategory::Electric, false,
                  {{"+", {-0.03f, 0.03f}}, {"−", {0.03f, 0.03f}}}, {0.045f, 0.03f}, 3.0};
  cellAa.kind = PartKind::Battery;
  parts.push_back(cellAa);
  // koszyk sześciu ogniw AA w szeregu, stała część poziomu 7 (zasilanie rezerwowe), poza paletą gracza
  PartType cellHolder{"cell_holder_6aa", "Koszyk 6 × AA", PartCategory::Electric, false,
                      {{"+", {-0.03f, 0.03f}}, {"−", {0.03f, 0.03f}}}, {0.045f, 0.03f}, 0.0};
  cellHolder.kind = PartKind::Battery;
  parts.push_back(cellHolder);

  PartType gearmotor{"gearmotor_12v_300", "Motoreduktor 12 V", PartCategory::Electric, true,
                     {{"+", {-0.02f, -0.045f}}, {"−", {0.02f, -0.045f}}}, {0.035f, 0.035f}, 35.0};
  gearmotor.kind = PartKind::Motor;
  gearmotor.motor = {12.0, 300.0, 2.0, 0.02, 393.15, 15.0, 0.15};
  gearmotor.rotorInertia = 5e-4;
  parts.push_back(gearmotor);

  // Silnik DC bez przekładni: 3000 obr/min, tarcie i wirnik dużo mniejsze niż w motoreduktorze
  PartType motorDc{"motor_dc", "Silnik DC 12 V", PartCategory::Electric, true,
                   {{"+", {-0.02f, -0.045f}}, {"−", {0.02f, -0.045f}}}, {0.035f, 0.035f}, 25.0};
  motorDc.kind = PartKind::Motor;
  motorDc.motor = {12.0, 3000.0, 2.0, 0.002, 393.15, 15.0, 0.15};
  motorDc.rotorInertia = 2e-5;
  parts.push_back(motorDc);

  parts.push_back({"switch", "Przełącznik", PartCategory::Electric, false,
                   {{"A", {-0.03f, 0.f}}, {"B", {0.03f, 0.f}}}, {0.03f, 0.015f}, 4.0, PartKind::Switch});
  // zworka nad płytką PCB, przewód między nóżkami co 4 oczka (4 cm w świecie płytki)
  parts.push_back({"jumper", "Zworka", PartCategory::Electric, false,
                   {{"A", {-0.02f, 0.f}}, {"B", {0.02f, 0.f}}}, {0.025f, 0.004f}, 1.0, PartKind::Jumper});
  // przycisk (zwarty tylko wciśnięty) i bezpiecznik topikowy
  PartType pushButton{"push_button", "Przycisk", PartCategory::Electric, false,
                      {{"A", {-0.02f, 0.f}}, {"B", {0.02f, 0.f}}}, {0.02f, 0.015f}, 2.0, PartKind::PushButton};
  // prąd styków, zwykły 1 A albo sygnałowy 0,05 A (sim::kSignalButtonRatedA)
  pushButton.params = {{"rating", "Prąd styków", "A", sim::kSignalButtonRatedA, 1.0, 0.05, 1.0, 2,
                        {sim::kSignalButtonRatedA, 1.0}}};
  parts.push_back(pushButton);
  PartType fuse{"fuse", "Bezpiecznik", PartCategory::Electric, false,
                {{"A", {-0.03f, 0.f}}, {"B", {0.03f, 0.f}}}, {0.03f, 0.008f}, 2.0};
  fuse.kind = PartKind::Fuse;
  // także samochodowe 10-30 A (spawarka: zwarcie z akumulatora)
  fuse.params = {{"rating", "Prąd znamionowy", "A", 0.5, 30.0, 0.5, 1.0, 1, {0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 30.0}}};
  parts.push_back(fuse);
  parts.push_back({"limit_switch", "Krańcówka", PartCategory::Electric, false,
                   {{"A", {-0.025f, 0.f}}, {"B", {0.025f, 0.f}}}, {0.025f, 0.012f}, 6.0, PartKind::LimitSwitch});

  // części elektryczne
  PartType resistor{"resistor", "Rezystor", PartCategory::Electric, false,
                    {{"A", {-0.045f, 0.f}}, {"B", {0.045f, 0.f}}}, {0.045f, 0.012f}, 1.0};
  resistor.kind = PartKind::Resistor;
  resistor.params = {{"resistance", "Opór", "Ω", 1.0, 1e5, 1.0, 470.0, 0, e12()}};
  parts.push_back(resistor);

  PartType lamp{"lamp", "Żarówka", PartCategory::Electric, false,
                {{"A", {-0.012f, -0.05f}}, {"B", {0.012f, -0.05f}}}, {0.03f, 0.05f}, 6.0};
  lamp.kind = PartKind::Lamp;
  lamp.params = {{"power", "Moc", "W", 3.0, 10.0, 1.0, 5.0, 0, {3.0, 5.0, 10.0}},
                 {"voltage", "Napięcie znamionowe", "V", 12.0, 24.0, 12.0, 12.0, 0, {12.0, 24.0}}};
  parts.push_back(lamp);

  PartType led{"led", "Dioda LED", PartCategory::Electric, false,
               {{"A", {-0.01f, -0.03f}}, {"K", {0.01f, -0.03f}}}, {0.015f, 0.025f}, 2.0};
  led.kind = PartKind::Led;
  parts.push_back(led);

  // diody na modelu wykładniczym (Shockley z R_s), obudowa osiowa jak rezystor; K, pasek katody
  PartType rectifier{"diode_1n4007", "Dioda 1N4007", PartCategory::Electric, false,
                     {{"A", {-0.035f, 0.f}}, {"K", {0.035f, 0.f}}}, {0.035f, 0.01f}, 1.0};
  rectifier.kind = PartKind::Diode;
  rectifier.diode = {7e-9, 1.8, 0.04, 0.0, 448.15, 0.3, 0.02};  // 1 A ciągłe, 175 °C złącza, 50 K/W
  parts.push_back(rectifier);

  PartType zener{"zener_5v1", "Dioda Zenera 5,1 V", PartCategory::Electric, false,
                 {{"A", {-0.035f, 0.f}}, {"K", {0.035f, 0.f}}}, {0.035f, 0.01f}, 2.0};
  zener.kind = PartKind::Diode;
  zener.diode = {1e-10, 1.5, 2.0, 5.1, 448.15, 0.05, 0.0033};  // 0,5 W: 300 K/W do otoczenia
  parts.push_back(zener);

  // mostek Graetza, cztery nóżki: ~1, +, −, ~2
  PartType bridge{"bridge_rectifier", "Mostek prostowniczy", PartCategory::Electric, false,
                  {{"~1", {-0.03f, -0.03f}}, {"+", {-0.01f, -0.03f}}, {"−", {0.01f, -0.03f}}, {"~2", {0.03f, -0.03f}}},
                  {0.035f, 0.025f}, 3.0};
  bridge.kind = PartKind::Bridge;
  bridge.diode = sim::kRectifierDiode;
  parts.push_back(bridge);

  // cewka na karkasie, L z suwaka
  PartType inductor{"inductor", "Cewka", PartCategory::Electric, false,
                    {{"A", {-0.03f, 0.f}}, {"B", {0.03f, 0.f}}}, {0.03f, 0.018f}, 0.0};
  inductor.kind = PartKind::Inductor;
  inductor.params = {{"inductance", "Indukcyjność", "mH", 1.0, 100.0, 1.0, 10.0, 0,
                      {1.0, 2.2, 4.7, 10.0, 22.0, 47.0, 100.0}}};
  parts.push_back(inductor);

  // transformator, uzwojenia P1-P2 i W1-W2 (model w transformerModel)
  PartType transformer2{"transformer", "Transformator", PartCategory::Electric, false,
                        {{"P1", {-0.03f, -0.03f}}, {"P2", {-0.01f, -0.03f}}, {"W1", {0.01f, -0.03f}}, {"W2", {0.03f, -0.03f}}},
                        {0.035f, 0.03f}, 0.0};
  transformer2.kind = PartKind::Transformer;
  transformer2.params = {{"ratio", "Przekładnia 1:n", "", 1.0, 2.5, 0.5, 2.5, 1, {1.0, 2.0, 2.5}}};
  parts.push_back(transformer2);

  // wejście napięcia przemiennego (uzwojenie transformatora), biegun ~1 dodatni w pierwszej połówce
  PartType ac{"ac_source", "Źródło przemienne", PartCategory::Electric, false,
              {{"~1", {-0.025f, -0.035f}}, {"~2", {0.025f, -0.035f}}}, {0.035f, 0.03f}, 0.0};
  ac.kind = PartKind::AcSource;
  ac.params = {{"amplitude", "Amplituda", "V", 3.0, 24.0, 1.0, 9.0, 0},
               {"frequency", "Częstotliwość", "Hz", 10.0, 100.0, 10.0, 50.0, 0}};
  parts.push_back(ac);

  // złącza zasilania na krawędzi płytki, stałe części poziomu (listwa zaciskowa 2-pin), poza paletą gracza.
  // Parametry (12 V, 0,1 Ω, 2 A / 0,1 s; 9 V RMS, 1 Ω, 120 °C) to DcSupplyParams i AcSupplyParams z Components.h.
  PartType supplyDc{"supply_12v_dc", "Zasilacz 12 V DC", PartCategory::Electric, false,
                    {{"+", {-0.025f, -0.035f}}, {"−", {0.025f, -0.035f}}}, {0.035f, 0.03f}, 0.0};
  supplyDc.kind = PartKind::DcSupply;
  // limit prądu ustawia poziom (część stała); domyślnie 2 A, „Przetwornica” ma 3 A
  supplyDc.params = {{"limit", "Limit prądu", "A", 2.0, 3.0, 1.0, 2.0, 0, {2.0, 3.0}}};
  parts.push_back(supplyDc);
  PartType transformer{"transformer_9v_ac", "Transformator 9 V AC", PartCategory::Electric, false,
                       {{"~1", {-0.025f, -0.035f}}, {"~2", {0.025f, -0.035f}}}, {0.035f, 0.03f}, 0.0};
  transformer.kind = PartKind::AcSource;
  parts.push_back(transformer);

  // dwa kawałki stali do spawania, część poziomu (mechanika poza paletą). A na stałym kawałku (lewym),
  // B na uchwycie ruchomego (prawego), który poziom przesuwa o `gap` z prędkością `speed` aż do zetknięcia.
  PartType weldPieces{"weld_pieces", "Kawałki stali", PartCategory::Electric, false,
                      {{"A", {-0.09f, -0.03f}}, {"B", {0.09f, -0.03f}}}, {0.1f, 0.025f}, 0.0, PartKind::WeldContact};
  weldPieces.material = MaterialId::Steel;
  weldPieces.params = {{"gap", "Szczelina", "m", 0.0, 0.1, 0.001, 0.02, 3},
                       {"speed", "Prędkość dojazdu", "m/s", 0.001, 0.5, 0.001, 0.02, 3}};
  weldPieces.group = PartGroup::Conduct;
  weldPieces.description =
      "Dwa kawałki stali: lewy stoi, prawy dojeżdża do niego. Styk ma opór 0,02 Ω i mało ciepła; gdy przez 50 ms trzyma "
      "co najmniej 1500 °C, kawałki się spawają, a opór spada do 0,001 Ω — obwód jest wtedy zwarty.";
  weldPieces.keywords = {"spaw", "stal", "styk", "zgrzewanie"};
  parts.push_back(weldPieces);

  // cewka impulsowa poziomu (duży karkas 10 cm) i dwa radia z pętlą odbiorczą, części poziomu
  PartType empCoil{"emp_coil", "Cewka impulsowa", PartCategory::Electric, false,
                   {{"A", {-0.02f, -0.12f}}, {"B", {0.02f, -0.12f}}}, {0.03f, 0.12f}, 0.0, PartKind::Inductor};
  empCoil.params = {{"inductance", "Indukcyjność", "mH", 1.0, 100.0, 1.0, 10.0, 0},
                    {"radius_cm", "Promień karkasu", "cm", 1.0, 20.0, 0.5, 10.0, 1}};
  empCoil.group = PartGroup::Passive;
  empCoil.description =
      "Cewka nadawcza o promieniu 10 cm i 10 mH (ok. 110 zwojów, opór 0,4 Ω). Prąd w niej tworzy pole magnetyczne, "
      "które w osi słabnie jak 1/r³; szybka zmiana tego prądu indukuje napięcie w pętlach radiów.";
  empCoil.keywords = {"cewka", "impuls", "emp", "nadajnik", "pole magnetyczne"};
  parts.push_back(empCoil);
  PartType radio{"radio", "Radio", PartCategory::Electric, false, {}, {0.05f, 0.16f}, 0.0, PartKind::Radio};
  radio.params = {{"turns", "Zwoje pętli", "", 1.0, 100.0, 1.0, 50.0, 0},
                  {"radius_cm", "Promień pętli", "cm", 1.0, 20.0, 0.5, 10.0, 1},
                  {"e_kryt_uj", "Energia krytyczna", "µJ", 0.001, 1000.0, 0.001, 0.02, 3},
                  {"shift", "Przesunięcie", "m", -0.2, 0.2, 0.01, 0.0, 2}};
  radio.group = PartGroup::Outputs;
  radio.description =
      "Radio z pętlą odbiorczą zwróconą do cewki. Zmienne pole cewki indukuje w pętli napięcie M·dI/dt, a prąd pętli "
      "grzeje delikatne wejście odbiornika (1 Ω). Gdy dostanie ono więcej niż energię krytyczną, radio się pali.";
  radio.keywords = {"radio", "odbiornik", "antena", "petla", "emp"};
  parts.push_back(radio);

  // tranzystory. TO-92 z wyprowadzeniami C, B, E (od lewej, płaska strona z przodu).
  PartType npn{"npn_bc547", "Tranzystor NPN BC547", PartCategory::Electric, false,
               {{"C", {-0.012f, -0.03f}}, {"B", {0.f, -0.03f}}, {"E", {0.012f, -0.03f}}}, {0.015f, 0.025f}, 1.0};
  npn.kind = PartKind::Bjt;
  npn.bjt = {false, 100.0, 1e-14, 0.6, 423.15};
  parts.push_back(npn);

  PartType pnp{"pnp_bc557", "Tranzystor PNP BC557", PartCategory::Electric, false,
               {{"C", {-0.012f, -0.03f}}, {"B", {0.f, -0.03f}}, {"E", {0.012f, -0.03f}}}, {0.015f, 0.025f}, 1.0};
  pnp.kind = PartKind::Bjt;
  pnp.bjt = {true, 100.0, 1e-14, 0.6, 423.15};
  parts.push_back(pnp);

  // TO-220 z radiatorem-wypustką u góry, wyprowadzenia G, D, S. R_on przy |U_GS| = 5 V.
  PartType nmos{"nmos_irlz44", "MOSFET N IRLZ44", PartCategory::Electric, false,
                {{"G", {-0.015f, -0.04f}}, {"D", {0.f, -0.04f}}, {"S", {0.015f, -0.04f}}}, {0.02f, 0.035f}, 4.0};
  nmos.kind = PartKind::Mosfet;
  nmos.mosfet = {false, 2.0, 0.5, 0.05, 1.5};
  parts.push_back(nmos);

  PartType pmos{"pmos_irf9540", "MOSFET P IRF9540", PartCategory::Electric, false,
                {{"G", {-0.015f, -0.04f}}, {"D", {0.f, -0.04f}}, {"S", {0.015f, -0.04f}}}, {0.02f, 0.035f}, 5.0};
  pmos.kind = PartKind::Mosfet;
  pmos.mosfet = {true, 2.0, 0.5, 0.2, 1.5};  // karta: 0,2 Ω przy 10 V; w grze przyjęte przy 5 V
  parts.push_back(pmos);

  // układy analogowe. DIP-8 z jednym układem; zaciski +, −, out, V+, V− wzdłuż dolnej krawędzi.
  PartType opamp{"opamp_lm358", "Wzmacniacz operacyjny LM358", PartCategory::Electric, false,
                 {{"+", {-0.024f, -0.03f}}, {"−", {-0.012f, -0.03f}}, {"out", {0.f, -0.03f}}, {"V+", {0.012f, -0.03f}},
                  {"V−", {0.024f, -0.03f}}},
                 {0.03f, 0.025f}, 2.0};
  opamp.kind = PartKind::OpAmp;
  opamp.opamp = {1e5, 0.5e6, 75.0, 1e-3, 0.0};
  parts.push_back(opamp);

  PartType comparator{"comparator_lm393", "Komparator LM393", PartCategory::Electric, false,
                      {{"+", {-0.024f, -0.03f}}, {"−", {-0.012f, -0.03f}}, {"out", {0.f, -0.03f}},
                       {"V+", {0.012f, -0.03f}}, {"V−", {0.024f, -0.03f}}},
                      {0.03f, 0.025f}, 2.0};
  comparator.kind = PartKind::OpAmp;
  comparator.opamp = {1e5, 0.5e6, 75.0, 1e-3, 0.05};  // histereza 50 mV: progi ±25 mV wokół wejścia −
  parts.push_back(comparator);

  // TO-220 jak MOSFET, wyprowadzenia IN, GND, OUT (od lewej, jak w karcie 7805)
  PartType regulator{"regulator_7805", "Stabilizator 7805", PartCategory::Electric, false,
                     {{"IN", {-0.015f, -0.04f}}, {"GND", {0.f, -0.04f}}, {"OUT", {0.015f, -0.04f}}}, {0.02f, 0.035f},
                     3.0};
  regulator.kind = PartKind::Regulator;
  parts.push_back(regulator);

  PartType capacitor{"capacitor", "Kondensator 16 V", PartCategory::Electric, false,
                     {{"+", {-0.012f, -0.04f}}, {"−", {0.012f, -0.04f}}}, {0.02f, 0.035f}, 0.0};
  capacitor.kind = PartKind::Capacitor;
  // także małe elektrolity 1-47 µF (generatory 50-100 Hz bez rezystorów ponad 0,25 W)
  capacitor.params = {{"capacitance", "Pojemność", "µF", 1.0, 4700.0, 1.0, 1000.0, 0,
                       {1.0, 2.2, 4.7, 10.0, 22.0, 47.0, 100.0, 220.0, 470.0, 1000.0, 2200.0, 4700.0}}};
  parts.push_back(capacitor);

  // G5c: przekaźnik (cewka i styki)
  PartType relay{"relay", "Przekaźnik 12 V", PartCategory::Electric, false,
                 {{"L+", {-0.04f, -0.03f}}, {"L−", {-0.02f, -0.03f}}, {"COM", {0.0f, -0.03f}},
                  {"NO", {0.02f, -0.03f}}, {"NC", {0.04f, -0.03f}}},
                 {0.05f, 0.03f}, 8.0};
  relay.kind = PartKind::Relay;
  parts.push_back(relay);
  // stycznik jak elektromagnes rozrusznika, cewka 12 V / 4 Ω (3 A), zadziała od 2 A, puszcza poniżej
  // 0,8 A, ruch 20 ms; jeden styk NO na 200 A (A-B). Bez styku NC.
  PartType contactor{"contactor_12v", "Stycznik 12 V", PartCategory::Electric, false,
                     {{"L+", {-0.03f, -0.035f}}, {"L−", {-0.01f, -0.035f}}, {"A", {0.01f, -0.035f}}, {"B", {0.03f, -0.035f}}},
                     {0.04f, 0.035f}, 25.0};
  contactor.kind = PartKind::Relay;
  contactor.relay = {4.0, 2.0, 0.8, 0.02, 200.0};
  parts.push_back(contactor);

  // mechanika
  PartType weight{"weight", "Ciężarek stalowy", PartCategory::Mechanical, false, {}, {0.04f, 0.04f}, 0.0};
  weight.kind = PartKind::Weight;
  weight.material = MaterialId::Steel;
  weight.params = {{"mass", "Masa", "kg", 0.1, 10.0, 0.1, 1.0, 1, {0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0}}};
  parts.push_back(weight);

  PartType lever{"lever", "Dźwignia drewniana", PartCategory::Mechanical, true, {}, {0.3f, 0.012f}, 0.0};
  lever.kind = PartKind::Lever;
  lever.material = MaterialId::Wood;
  lever.params = {{"length", "Długość", "m", 0.2, 1.2, 0.1, 0.6, 1}};
  parts.push_back(lever);

  PartType spring{"spring", "Sprężyna z płytką", PartCategory::Mechanical, false, {}, {0.045f, 0.065f}, 0.0};
  spring.kind = PartKind::Spring;
  spring.material = MaterialId::Steel;
  spring.params = {{"stiffness", "Sztywność", "N/m", 50.0, 2000.0, 50.0, 200.0, 0, {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0}}};
  parts.push_back(spring);

  PartType piston{"piston", "Tłok z prowadnicą", PartCategory::Mechanical, false, {}, {0.03f, 0.09f}, 0.0};
  piston.kind = PartKind::Piston;
  piston.material = MaterialId::Steel;
  piston.params = {{"stroke", "Skok", "m", 0.01, 0.3, 0.01, 0.05, 2, {0.01, 0.02, 0.05, 0.1, 0.15, 0.2, 0.3}}};
  parts.push_back(piston);

  PartType gear{"gear", "Koło zębate", PartCategory::Mechanical, true, {}, {0.1f, 0.1f}, 0.0};
  gear.kind = PartKind::Gear;
  gear.params = {{"teeth", "Zęby", "", 8.0, 60.0, 1.0, 20.0, 0}};
  parts.push_back(gear);

  PartType wheel{"wheel", "Koło gumowe", PartCategory::Mechanical, true, {}, {0.1f, 0.1f}, 0.0};
  wheel.kind = PartKind::Wheel;
  wheel.material = MaterialId::Rubber;
  wheel.params = {{"radius", "Promień", "m", 0.03, 0.20, 0.01, 0.10, 2}};
  parts.push_back(wheel);

  PartType bucket{"bucket_wheel_r30", "Koło czerpakowe", PartCategory::Mechanical, true, {},
                  {0.33f, 0.33f}, 0.0};
  bucket.kind = PartKind::BucketWheel;
  bucket.material = MaterialId::Wood;
  parts.push_back(bucket);

  PartType ball{"ball_wood_r3", "Kulka drewniana", PartCategory::Mechanical, false, {},
                {0.03f, 0.03f}, 0.0};
  ball.kind = PartKind::Ball;
  ball.radius = 0.03f;
  ball.material = MaterialId::Wood;
  parts.push_back(ball);

  PartType steelBall{"ball_steel_r35", "Kulka stalowa", PartCategory::Mechanical, false, {},
                     {0.035f, 0.035f}, 0.0};
  steelBall.kind = PartKind::Ball;
  steelBall.radius = 0.035f;
  steelBall.material = MaterialId::Steel;
  parts.push_back(steelBall);

  // H: belki 2 × 2 cm; długość i kąt z parametrów (pos = początek). Krok suwaka 5 cm, belka z dwóch punktów
  // siatki może mieć dowolną długość w zakresie, więc walidacja nie sprawdza kroku belek.
  const struct { std::string_view id, name; MaterialId material; double price; } beams[] = {
      {"beam_wood", "Belka drewniana", MaterialId::Wood, 0.0}, {"beam_steel", "Belka stalowa", MaterialId::Steel, 0.0}};
  for (const auto& b : beams) {
    PartType beam{b.id, b.name, PartCategory::Mechanical, false, {}, {0.01f, 0.01f}, b.price};
    beam.kind = PartKind::Beam;
    beam.material = b.material;
    beam.params = {{"length", "Długość", "m", kBeamMinLength, kBeamMaxLength, 0.05, 1.0, 2},
                   {"angle_deg", "Kąt", "°", -180.0, 180.0, 1.0, 0.0, 0}};
    parts.push_back(beam);
  }

  applyPartInfo(parts);
  applyPackages(parts);
  return parts;
}

const std::vector<PartType>& catalog() {
  static const std::vector<PartType> parts = buildCatalog();
  return parts;
}

}  // namespace

std::string_view groupId(PartGroup g) {
  constexpr std::string_view ids[] = {"power", "conduct", "passive", "semis", "ics", "outputs"};
  return ids[static_cast<int>(g)];
}

std::string_view groupName(PartGroup g) {
  constexpr std::string_view names[] = {"Zasilanie", "Przewodzenie", "Elementy bierne", "Półprzewodniki",
                                        "Układy scalone", "Wyjścia"};
  return names[static_cast<int>(g)];
}

std::string foldPolish(std::string_view text) {
  // UTF-8: małe i wielkie ą ć ę ł ń ó ś ź ż -> litery łacińskie
  struct Fold {
    std::string_view from;
    char to;
  };
  constexpr Fold folds[] = {{"ą", 'a'}, {"Ą", 'a'}, {"ć", 'c'}, {"Ć", 'c'}, {"ę", 'e'}, {"Ę", 'e'}, {"ł", 'l'},
                            {"Ł", 'l'}, {"ń", 'n'}, {"Ń", 'n'}, {"ó", 'o'}, {"Ó", 'o'}, {"ś", 's'}, {"Ś", 's'},
                            {"ź", 'z'}, {"Ź", 'z'}, {"ż", 'z'}, {"Ż", 'z'}};
  std::string out;
  for (size_t i = 0; i < text.size();) {
    bool matched = false;
    for (const Fold& f : folds) {
      if (text.compare(i, f.from.size(), f.from) == 0) {
        out += f.to;
        i += f.from.size();
        matched = true;
        break;
      }
    }
    if (matched) continue;
    const unsigned char c = static_cast<unsigned char>(text[i++]);
    out += c < 0x80 ? static_cast<char>(std::tolower(c)) : static_cast<char>(c);
  }
  return out;
}

const PartType* findPartType(std::string_view id) {
  const auto& parts = catalog();
  const auto it = std::find_if(parts.begin(), parts.end(), [&](const PartType& p) { return p.id == id; });
  return it == parts.end() ? nullptr : &*it;
}

std::span<const PartType> allPartTypes() { return catalog(); }

bool partMatchesSearch(const PartType& type, std::string_view search) {
  std::string haystack = foldPolish(type.displayName) + ' ' + foldPolish(type.id);
  for (std::string_view k : type.keywords) haystack += ' ' + foldPolish(k);
  std::string word;
  const std::string folded = foldPolish(search) + ' ';
  for (char c : folded) {
    if (c != ' ' && c != '	') {
      word += c;
      continue;
    }
    if (!word.empty() && haystack.find(word) == std::string::npos) return false;
    word.clear();
  }
  return true;
}

const ParamDef* findParam(const PartType& type, std::string_view key) {
  const auto it = std::find_if(type.params.begin(), type.params.end(), [&](const ParamDef& d) { return d.key == key; });
  return it == type.params.end() ? nullptr : &*it;
}

double paramValue(const PartType& type, const PlacedPart& part, std::string_view key) {
  if (const auto it = part.params.find(std::string(key)); it != part.params.end()) return it->second;
  const ParamDef* def = findParam(type, key);
  return def != nullptr ? def->defaultValue : 0.0;
}

int gearTeeth(const PartType& type, const PlacedPart& part) {
  return static_cast<int>(std::lround(paramValue(type, part, "teeth")));
}

float gearRadius(const PartType& type, const PlacedPart& part) { return gearTeeth(type, part) * kGearModuleHalf; }

float wheelRadius(const PartType& type, const PlacedPart& part) {
  return type.kind == PartKind::Wheel ? static_cast<float>(paramValue(type, part, "radius")) : type.radius;
}

int packagePinTerminal(const Package& pkg, size_t pin) {
  if (pkg.pinTerminal.empty()) return static_cast<int>(pin);
  return pin < pkg.pinTerminal.size() ? pkg.pinTerminal[pin] : -1;
}

WeldPieceBoxes weldPieceBoxes(double gap) {
  const float g = static_cast<float>(std::max(0.0, gap));
  return {{-0.05f, 0.f}, {0.05f + g, 0.f}, {0.05f, 0.012f}};
}

bool packageIsRound(PackageStyle s) {
  return s == PackageStyle::Electrolytic || s == PackageStyle::Led || s == PackageStyle::LampSocket;
}

std::vector<std::string> terminalMarks(const PartType& type) {
  if (!type.package || (type.package->style != PackageStyle::TerminalBlock && type.package->style != PackageStyle::MotorCan)) return {};
  const std::string_view pinout = type.package->pinout;
  const size_t dash = pinout.find(" — ");
  const std::string_view head = pinout.substr(0, dash);
  std::vector<std::string> marks;
  size_t at = 0;
  while (at <= head.size()) {
    const size_t comma = head.find(", ", at);
    const std::string_view mark = head.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at);
    if (mark != "+" && mark != "−" && mark != "~") return {};
    marks.emplace_back(mark);
    if (comma == std::string_view::npos) break;
    at = comma + 2;
  }
  return marks.size() == type.package->pins.size() ? marks : std::vector<std::string>{};
}

sim::BatteryParams batteryParams(const PartType& type, const PlacedPart& part) {
  if (type.id == "cell_aa") return {kCellAaVolts, kCellAaInternalOhms, kCellAaCapacityAh};
  if (type.id == "cell_holder_6aa") return {6.0 * kCellAaVolts, 6.0 * kCellAaInternalOhms, kCellAaCapacityAh};
  const double volts = paramValue(type, part, "voltage");
  // ogniwa po 3 V w szeregu: opór wewnętrzny rośnie z ich liczbą (12 V -> 0,05 Ω)
  return {volts, 0.05 * volts / 12.0, paramValue(type, part, "capacity")};
}

double inductorOhms(double millihenry) { return kInductorBaseOhms + kInductorOhmsPerMh * millihenry; }

TransformerModel transformerModel(const PartType& type, const PlacedPart& part) {
  const double n = paramValue(type, part, "ratio");
  const double secondaryH = n * n * kTransformerPrimaryH;
  return {kTransformerPrimaryH, kTransformerPrimaryOhms, secondaryH, n * n * kTransformerPrimaryOhms,
          kTransformerCoupling * std::sqrt(kTransformerPrimaryH * secondaryH)};
}

double loopTurnInductance(double radiusM, double wireRadiusM) {
  return sim::kMu0 * radiusM * (std::log(8.0 * radiusM / wireRadiusM) - 2.0);
}

CoilGeometry coilGeometry(const PartType& type, const PlacedPart& part) {
  const double radius = (findParam(type, "radius_cm") != nullptr ? paramValue(type, part, "radius_cm") : 3.0) * 1e-2;
  const double henry = paramValue(type, part, "inductance") * 1e-3;
  return {std::sqrt(henry / loopTurnInductance(radius, kCoilWireRadiusM)), kPi * radius * radius};
}

RadioModel radioModel(const PartType& type, const PlacedPart& part) {
  constexpr double kCopperOhmM = 1.72e-8;
  const double n = paramValue(type, part, "turns");
  const double radius = paramValue(type, part, "radius_cm") * 1e-2;
  const double wireArea = kPi * kRadioWireRadiusM * kRadioWireRadiusM;
  const Vec2 pos = part.pos + Vec2{static_cast<float>(paramValue(type, part, "shift")), 0.f};
  return {n, kPi * radius * radius, n * n * loopTurnInductance(radius, kRadioWireRadiusM),
          kCopperOhmM * n * 2.0 * kPi * radius / wireArea, paramValue(type, part, "e_kryt_uj") * 1e-6, pos};
}

double radioMutual(const PartType& coilType, const PlacedPart& coil, const PartType& radioType, const PlacedPart& radio) {
  const CoilGeometry c = coilGeometry(coilType, coil);
  const RadioModel r = radioModel(radioType, radio);
  const Vec2 d = r.pos - coil.pos;
  return r.turns * sim::mutualFromDipole(c.turns, c.areaM2, r.areaM2, std::hypot(d.x, d.y));
}

double partPrice(const PartType& type, const PlacedPart& part) {
  // ceny w pełnych złotych, rosną z rozmiarem, a gracz widzi tę samą liczbę w palecie i w wyniku
  switch (type.kind) {
    case PartKind::Gear: return std::round(1.0 + 0.15 * gearTeeth(type, part));
    case PartKind::Wheel: return std::round(2.0 + 30.0 * wheelRadius(type, part));
    case PartKind::Battery:
      return type.params.empty() ? type.priceZl : std::round(10.0 + 2.5 * paramValue(type, part, "voltage") +
                                               40.0 * (paramValue(type, part, "capacity") - 0.05));
    case PartKind::Lamp: return std::round(4.0 + 0.5 * paramValue(type, part, "power"));
    case PartKind::Weight: return std::round(1.0 + 0.8 * paramValue(type, part, "mass"));
    case PartKind::Lever: return std::round(1.0 + 3.0 * paramValue(type, part, "length"));
    case PartKind::Spring: return std::round(3.0 + 0.002 * paramValue(type, part, "stiffness"));
    case PartKind::Piston: return std::round(5.0 + 20.0 * paramValue(type, part, "stroke"));
    case PartKind::Beam: {  // za metr: drewno 3 zł, stal 8 zł
      const double perM = type.material == sim::MaterialId::Steel ? 8.0 : 3.0;
      return std::round(perM * paramValue(type, part, "length"));
    }
    case PartKind::Capacitor: return std::round(2.0 + 0.002 * paramValue(type, part, "capacitance"));
    case PartKind::Inductor: return std::round(2.0 + 0.05 * paramValue(type, part, "inductance"));
    case PartKind::AcSource: return std::round(8.0 + 0.5 * paramValue(type, part, "amplitude"));
    case PartKind::Transformer: return std::round(15.0 + 2.0 * paramValue(type, part, "ratio"));
    default: return type.priceZl;
  }
}

std::pair<double, double> paramRange(const PartType& type, const ParamDef& def, const Level& level) {
  std::pair<double, double> range{def.min, def.max};
  const auto it = level.paramLimits.find(std::string(type.id) + "." + std::string(def.key));
  if (it != level.paramLimits.end()) {
    range.first = std::max(range.first, it->second.first);
    range.second = std::min(range.second, it->second.second);
  }
  if (range.first > range.second) range = {def.min, def.max};  // błędny limit, validateLevel go zgłasza
  return range;
}

std::string formatParam(const ParamDef& def, double value) {
  if (def.unit == "Ω") {  // rezystory: 4,7 Ω, 470 Ω, 4,7 kΩ, 47 kΩ
    if (value >= 1000.0) return formatDecimal(value / 1000.0, value < 10000.0 ? 1 : 0) + " kΩ";
    return formatDecimal(value, value < 10.0 ? 1 : 0) + " Ω";
  }
  if (def.unit == "µF" && value < 10.0 && value != std::floor(value)) return formatDecimal(value, 1) + " µF";  // 2,2 µF, 4,7 µF
  return formatDecimal(value, def.decimals) + (def.unit.empty() ? "" : " " + std::string(def.unit));
}

double snapParam(const ParamDef& def, std::pair<double, double> range, double value) {
  if (!def.values.empty()) {  // lista wartości: najbliższa w zakresie (gdy żadnej, najbliższa w ogóle)
    double best = def.values.front();
    bool found = false;
    for (double v : def.values) {
      const bool inRange = v >= range.first - 1e-9 && v <= range.second + 1e-9;
      if (found && !inRange) continue;
      if (!found && inRange) {
        found = true;
        best = v;
        continue;
      }
      if (std::abs(v - value) < std::abs(best - value)) best = v;
    }
    return best;
  }
  const double stepped = def.min + std::round((value - def.min) / def.step) * def.step;
  // zakres poziomu może nie leżeć na siatce kroku, wtedy najbliższy krok wewnątrz zakresu
  const double lo = def.min + std::ceil((range.first - def.min) / def.step - 1e-9) * def.step;
  const double hi = def.min + std::floor((range.second - def.min) / def.step + 1e-9) * def.step;
  return std::clamp(stepped, lo, std::max(lo, hi));
}

std::map<std::string, double> defaultParams(const PartType& type, const Level& level) {
  std::map<std::string, double> params;
  for (const ParamDef& def : type.params) {
    params[std::string(def.key)] = snapParam(def, paramRange(type, def, level), def.defaultValue);
  }
  return params;
}

double wirePricePerM(double crossSectionMm2) {
  return kWirePricePerM + 2.0 * (crossSectionMm2 - 0.5);  // 0,5 mm² -> 2 zł/m, każdy 1 mm² więcej -> +2 zł/m
}

double nearestWireSection(double crossSectionMm2) {
  double best = kWireCrossSectionsMm2[0];
  for (double s : kWireCrossSectionsMm2) {
    if (std::abs(s - crossSectionMm2) < std::abs(best - crossSectionMm2)) best = s;
  }
  return best;
}

Vec2 rotateQuarter(Vec2 v, int rotationQuarter) {
  switch (((rotationQuarter % 4) + 4) % 4) {
    case 1: return {-v.y, v.x};
    case 2: return {-v.x, -v.y};
    case 3: return {v.y, -v.x};
    default: return v;
  }
}

Vec2 rotatedFootprintHalf(const PartType& type, int rotationQuarter) {
  const Vec2 h = type.footprintHalf;
  return (rotationQuarter % 2 == 0) ? h : Vec2{h.y, h.x};
}

Vec2 footprintHalf(const PartType& type, const PlacedPart& part) {
  switch (type.kind) {
    case PartKind::Gear: {
      const float r = gearRadius(type, part);
      return {r, r};
    }
    case PartKind::Wheel: {
      const float r = wheelRadius(type, part);
      return {r, r};
    }
    case PartKind::Weight: {  // stalowa kostka o grubości kDepth: bok = √(m / (ρ·d))
      const double side = std::sqrt(paramValue(type, part, "mass") / (sim::material(type.material).density * sim::kDepth));
      const float h = static_cast<float>(side / 2.0);
      return {h, h};
    }
    case PartKind::Lever: {
      const Vec2 h{static_cast<float>(paramValue(type, part, "length") / 2.0), type.footprintHalf.y};
      return part.rotationQuarter % 2 == 0 ? h : Vec2{h.y, h.x};
    }
    case PartKind::Piston: {
      const Vec2 h{type.footprintHalf.x, static_cast<float>(paramValue(type, part, "stroke") / 2.0) + 0.03f};
      return part.rotationQuarter % 2 == 0 ? h : Vec2{h.y, h.x};
    }
    case PartKind::Beam: {  // pole osiowe obejmujące belkę (środek leży w środku belki, nie w pos)
      const auto [a, b] = beamEnds(part);
      const float h = static_cast<float>(kBeamSide / 2.0);
      return {std::abs(b.x - a.x) / 2.f + h, std::abs(b.y - a.y) / 2.f + h};
    }
    default:
      return rotatedFootprintHalf(type, part.rotationQuarter);
  }
}

std::pair<Vec2, Vec2> beamEnds(const PlacedPart& part) {
  const PartType* type = findPartType(part.type);
  const double length = type != nullptr ? paramValue(*type, part, "length") : 0.0;
  const double angle = (type != nullptr ? paramValue(*type, part, "angle_deg") : 0.0) * 3.14159265358979323846 / 180.0;
  return {part.pos, part.pos + Vec2{static_cast<float>(length * std::cos(angle)), static_cast<float>(length * std::sin(angle))}};
}

double partMass(const PartType& type, const PlacedPart& part) {
  const double density = sim::material(type.material).density;
  switch (type.kind) {
    case PartKind::Beam: return density * kBeamSide * kBeamSide * paramValue(type, part, "length");
    case PartKind::Battery: return 2.5 * paramValue(type, part, "voltage") / 12.0;
    case PartKind::Weight: return paramValue(type, part, "mass");
    case PartKind::Gear:
    case PartKind::Wheel: {
      const double r = type.kind == PartKind::Gear ? gearRadius(type, part) : wheelRadius(type, part);
      return density * 3.14159265358979323846 * r * r * sim::kDepth;
    }
    case PartKind::Ball: return density * 4.0 / 3.0 * 3.14159265358979323846 * type.radius * type.radius * type.radius;
    case PartKind::Motor: return type.id == "motor_dc" ? 0.25 : 0.4;
    case PartKind::BucketWheel:  // ramię 2 × 25,5 cm, ścianki 2 × 10 × 1 cm, dno 1 × 10 cm (bucketWheelBoxes)
      return density * (0.02 * 0.255 + 2.0 * 0.1 * 0.01 + 0.01 * 0.1) * sim::kDepth;
    default: {  // bryła o obrysie części i grubości kDepth
      const Vec2 h = footprintHalf(type, part);
      return density * 4.0 * h.x * h.y * sim::kDepth;
    }
  }
}

bool isJointInventoryKey(std::string_view key) {
  return key == kInventoryBolt || key == kInventoryPin || key == kInventoryAnchor;
}

double pinBreakForce(const PartType& a, const PartType* b) {
  const auto limit = [](const PartType& t) {  // drewno 1000 N (start 1500 N), stal 6000 N
    switch (t.material) {
      case sim::MaterialId::Steel:
      case sim::MaterialId::Concrete:
      case sim::MaterialId::Copper: return 6000.0;
      default: return 1000.0;
    }
  };
  return b == nullptr ? limit(a) : std::min(limit(a), limit(*b));
}

bool normalizeLegacyPart(PlacedPart& part) {
  for (const LegacyType& l : kLegacy) {
    if (part.type != l.id) continue;
    part.type = l.type;
    part.params.try_emplace(std::string(l.param), l.value);
    return true;
  }
  return false;
}

std::string normalizeLegacyTypeId(std::string_view id) {
  for (const LegacyType& l : kLegacy) {
    if (id == l.id) return std::string(l.type);
  }
  return std::string(id);
}

}  // namespace game

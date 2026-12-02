// Treść kart Poradnika: opisy, wzory, żywe obwody.

#include "game/Guide.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "core/Format.h"
#include "game/PartCatalog.h"
#include "game/Validate.h"

namespace game {

namespace {

// Opisy kart: 2-4 krótkie zdania dla ucznia, jeden wzór i jego objaśnienie. Kolejność bez znaczenia,
// guideCards() układa je jak paleta.
const std::vector<GuideCard>& cardTable() {
  static const std::vector<GuideCard> cards = {
      {"battery",
       "Akumulator to magazyn energii, który daje stałe napięcie. Ma plus i minus: prąd wypływa z plusa, przechodzi "
       "przez obwód i wraca do minusa. Im wyższe napięcie, tym mocniej „pcha” prąd przez części.",
       "I = U / R", "R — opór żarówki; rozgrzana ma go więcej, więc prąd rośnie wolniej niż napięcie"},
      {"cell_aa",
       "Ogniwo AA to zwykła bateria „paluszek”: 1,5 V i mały zapas energii. Kilka ogniw połączonych szeregowo daje "
       "wyższe napięcie. Przez mały opór popłynie z niego duży prąd i szybko się wyczerpie.",
       "I = U / R", "U = 1,5 V, R — opór rezystora"},
      {"regulator_7805",
       "Stabilizator 7805 robi z wyższego napięcia stałe 5 V. Ma trzy nóżki: wejście, masę i wyjście. Działa, gdy na "
       "wejściu jest co najmniej około 7 V; nadmiar napięcia zamienia w ciepło.",
       "U_WY = 5 V", "gdy U_WE ≥ około 7 V; przy niższym wyjście spada"},
      {"switch",
       "Przełącznik zamyka albo otwiera obwód. Zwarty przepuszcza prąd, rozwarty go przerywa. Prąd płynie tylko w "
       "zamkniętej pętli.",
       "zwarty — prąd płynie", "rozwarty — prąd nie płynie, żarówka gaśnie"},
      {"ac_source",
       "Źródło przemienne daje napięcie, które 50 razy na sekundę przechodzi pełny cykl, więc prąd zmienia kierunek "
       "100 razy na sekundę. Żarówce to nie przeszkadza, bo grzeje się prądem płynącym w obie strony. Wartość "
       "skuteczna jest mniejsza od szczytowej.",
       "U_sk = U_m / √2", "U_m — amplituda (szczyt); żarówka świeci jak przy stałym U_sk"},
      {"push_button",
       "Przycisk zwiera obwód tylko wtedy, gdy go trzymasz. Po puszczeniu sam się rozwiera. W grze wciskasz go myszą "
       "w trakcie biegu.",
       "wciśnięty — prąd płynie", "puszczony — prąd nie płynie"},
      {"fuse",
       "Bezpiecznik chroni obwód przed zbyt dużym prądem. Gdy prąd jest dużo większy od znamionowego, drucik w środku "
       "się topi i przerywa obwód. Wtedy już nic nie płynie.",
       "I = P / U", "żarówka 10 W bierze ok. 0,83 A — za dużo dla bezpiecznika 0,5 A"},
      {"jumper",
       "Zworka to kawałek gołego drutu na płytce. Łączy dwa punkty nad innymi ścieżkami, tam gdzie ścieżki musiałyby "
       "się przeciąć. Elektrycznie to zwykłe połączenie.",
       "I_zworki = I_obwodu", "przez zworkę płynie ten sam prąd co przez resztę obwodu"},
      {"contactor_12v",
       "Stycznik to duży przekaźnik: mały prąd w cewce zamyka gruby styk na bardzo duży prąd. Tak działa "
       "elektromagnes rozrusznika w samochodzie. Cewka 12 V pobiera około 3 A.",
       "I = U / R", "cewka: 12 V / 4 Ω = 3 A"},
      {"relay",
       "Przekaźnik to przełącznik sterowany prądem. Gdy przez cewkę płynie prąd, elektromagnes przyciąga styk i COM "
       "łączy się z NO. Mały obwód steruje wtedy drugim, osobnym obwodem.",
       "cewka zasilona — COM łączy się z NO", "bez prądu w cewce COM łączy się z NC"},
      {"resistor",
       "Rezystor ogranicza prąd. Im większy opór, tym mniejszy prąd popłynie przy tym samym napięciu. Chroni na "
       "przykład diodę LED przed spaleniem.",
       "I = (U − U_LED) / R", "U = 12 V, U_LED ≈ 2 V — spadek na diodzie LED"},
      {"capacitor",
       "Kondensator gromadzi ładunek jak mały zbiornik. Ładuje się przez rezystor stopniowo, a nie od razu. Im "
       "większa pojemność, tym dłużej trwa ładowanie.",
       "U(t) = U · (1 − e^(−t / RC))", "po czasie τ = R·C kondensator ma około 63 % napięcia"},
      {"inductor",
       "Cewka to zwinięty drut, który hamuje zmiany prądu. Dla prądu przemiennego ma opór tym większy, im większa "
       "indukcyjność. Dlatego żarówka za dużą cewką świeci słabiej.",
       "X_L = 2π · f · L", "opór cewki dla prądu przemiennego; 100 mH przy 50 Hz to ok. 31 Ω"},
      {"transformer",
       "Transformator to dwa uzwojenia na wspólnym rdzeniu. Zmieniający się prąd w uzwojeniu pierwotnym indukuje "
       "we wtórnym napięcie n razy większe. Prąd stały nie przechodzi na drugą stronę: wtórne milczy.",
       "U_W ≈ n · U_P", "tylko gdy prąd pierwotnego się zmienia, np. 50 razy na sekundę"},
      {"bridge_rectifier",
       "Mostek prostowniczy to cztery diody w jednej obudowie. Zamienia prąd przemienny na płynący zawsze w jedną "
       "stronę. Na wyjściu dostajesz napięcie tętniące: skacze od zera do szczytu, ale ma zawsze ten sam znak.",
       "U_m ≈ U_WE − 2 · 0,7 V", "dwie diody przewodzą naraz"},
      {"diode_1n4007",
       "Dioda przepuszcza prąd tylko w jedną stronę: od anody A do katody K. Odwrócona blokuje prąd. Pasek na "
       "obudowie oznacza katodę.",
       "U_D ≈ 0,7 V", "spadek napięcia na przewodzącej diodzie"},
      {"zener_5v1",
       "Dioda Zenera wpięta odwrotnie trzyma stałe napięcie 5,1 V. Poniżej tego napięcia prawie nie przewodzi, a "
       "powyżej przepuszcza tyle prądu, ile trzeba. Rezystor przed nią ogranicza ten prąd.",
       "U_Z = 5,1 V", "gdy napięcie zasilania jest wyższe"},
      {"npn_bc547",
       "Tranzystor NPN to wzmacniacz prądu: mały prąd bazy B otwiera sto razy większy prąd kolektora C. Większy opór "
       "w bazie daje mniejszy prąd bazy, więc i mniejszy prąd kolektora. Gdy prąd bazy jest za duży, tranzystor się "
       "nasyca: prąd kolektora już nie rośnie, bo ogranicza go rezystor kolektora.",
       "I_C = β · I_B", "β ≈ 100, I_B = (12 V − 0,65 V) / R_B"},
      {"pnp_bc557",
       "Tranzystor PNP działa jak NPN, ale „od plusa”: emiter jest przy plusie, a bazę ściągasz w dół. Mały prąd "
       "bazy steruje sto razy większym prądem kolektora. Za duży prąd bazy nasyca tranzystor i prąd przestaje rosnąć.",
       "I_C = β · I_B", "β ≈ 100, I_B = (12 V − 0,65 V) / R_B"},
      {"nmos_irlz44",
       "MOSFET N to klucz sterowany napięciem. Ma bramkę G (sterowanie), dren D (tędy wchodzi prąd obciążenia) i "
       "źródło S (wspólna nóżka, tu przy minusie). Poniżej około 2 V na bramce klucz jest zamknięty, a kilka woltów "
       "wyżej otwiera się w pełni.",
       "U_GS < 2 V — nie przewodzi", "U_GS ≥ ok. 3 V — przewodzi w pełni, prąd ogranicza żarówka"},
      {"pmos_irf9540",
       "MOSFET P to klucz od strony plusa. Źródło S (wspólna nóżka) jest przy plusie, dren D prowadzi prąd do "
       "obciążenia, a bramkę G ściągasz w dół. Gdy bramka jest o więcej niż 2 V niżej niż źródło, klucz przewodzi.",
       "U_SG < 2 V — nie przewodzi", "U_SG ≥ ok. 3 V — przewodzi w pełni, prąd ogranicza żarówka"},
      {"opamp_lm358",
       "Wzmacniacz operacyjny wzmacnia różnicę napięć między wejściami + i −. Z dwoma rezystorami w pętli zwrotnej "
       "wzmacnia napięcie dokładnie tyle razy, ile chcesz.",
       "U_WY = U_WE · (1 + R_f / R_g)", "U_WE ≈ 1,1 V, R_g = 10 kΩ"},
      {"comparator_lm393",
       "Komparator porównuje dwa napięcia: gdy wejście + jest wyżej niż −, wyjście idzie w górę, a gdy niżej — w dół. "
       "Ma małą histerezę: próg włączenia i wyłączenia różni się o 50 mV, żeby wyjście nie drgało przy samym progu.",
       "U+ > U− ⇒ wyjście wysoko", "tu U− = 6 V; LED świeci, gdy U+ przekroczy 6 V"},
      {"lamp",
       "Żarówka świeci, bo prąd rozgrzewa cienki drucik z wolframu. Im wyższe napięcie, tym jaśniej świeci. Zimny "
       "drucik ma mały opór, więc na starcie płynie większy prąd.",
       "P = U · I", "moc i jasność rosną z napięciem"},
      {"led",
       "Dioda LED świeci, gdy prąd płynie od anody A (dłuższa nóżka) do katody K. Jasność rośnie z prądem, a pełna "
       "jest przy 20 mA. Zawsze potrzebuje rezystora w szeregu.",
       "I = (U − 2 V) / R", "R = 470 Ω; 2 V — spadek na czerwonej LED"},
      {"motor_dc",
       "Silnik prądu stałego zamienia prąd na ruch obrotowy. Im wyższe napięcie, tym szybciej się kręci. Po "
       "zablokowaniu pobiera duży prąd i się grzeje.",
       "n ~ U", "obroty rosną z napięciem"},
  };
  return cards;
}

const PartType& typeOf(std::string_view id) {
  const PartType* t = findPartType(id);
  if (t == nullptr) throw std::out_of_range("brak typu części: " + std::string(id));
  return *t;
}

constexpr float kPartGap = 0.05f;      // odstęp korpusów w rzędzie
constexpr float kChannelGap = 0.03f;   // pierwszy kanał przewodów pod najniższym punktem części
constexpr float kChannelStep = 0.012f; // każdy przewód we własnym kanale
constexpr float kSideStep = 0.012f;    // zacisk z boku: najpierw krok na zewnątrz, potem w dół

// Obwód karty na stole: części w jednym rzędzie, przewody biegną kanałami pod częściami (nie przecinają korpusów).
struct Builder {
  struct Link {
    Endpoint a, b;
  };
  GuideCircuit c;
  std::vector<Link> links;
  float cursor = 0.f;

  Builder(std::string_view id, std::string caption) {
    c.id = std::string(id);
    c.caption = std::move(caption);
    Level& l = c.level;
    l.id = "poradnik_" + c.id;
    l.name = "Poradnik";
    l.description = "Żywy obwód karty poradnika.";
    l.sandbox = true;
    l.timeLimitS = 600.0;
    c.solution.levelId = l.id;
  }
  // Część na prawo od poprzedniej. Źródła z zaciskami u góry stoją obrócone o 180°, żeby zaciski były na dole.
  Builder& part(int id, std::string_view type, std::map<std::string, double> params = {}) {
    PlacedPart p{id, std::string(type), {}};
    p.params = std::move(params);
    if (type == "battery" || type == "cell_aa") p.rotationQuarter = 2;
    const Vec2 half = footprintHalf(typeOf(type), p);
    p.pos = {cursor + half.x, 0.f};
    cursor = p.pos.x + half.x + kPartGap;
    c.solution.parts.push_back(std::move(p));
    return *this;
  }
  Builder& battery(double volts = 12.0) { return part(100, "battery", {{"voltage", volts}, {"capacity", 0.3}}); }
  Builder& ac(double amplitude = 17.0) { return part(100, "ac_source", {{"amplitude", amplitude}, {"frequency", 50.0}}); }
  Builder& wire(int a, int ta, int b, int tb) {
    links.push_back({{a, ta}, {b, tb}});
    return *this;
  }
  Builder& ret(int a, int ta, int b = 100, int tb = 1) { return wire(a, ta, b, tb); }

  Builder& slider(std::string label, int partId, std::string key, std::vector<double> values, size_t initial) {
    GuideSlider& s = c.slider;
    s.label = std::move(label);
    s.partId = partId;
    s.target = GuideTarget::Param;
    s.key = std::move(key);
    s.values = std::move(values);
    s.initial = initial;
    const PlacedPart* p = nullptr;
    for (const PlacedPart& q : c.solution.parts) {
      if (q.id == partId) p = &q;
    }
    const ParamDef* def = p == nullptr ? nullptr : findParam(typeOf(p->type), s.key);
    if (def == nullptr) throw std::out_of_range("suwak poradnika bez parametru: " + c.id);
    for (double v : s.values) s.texts.push_back(formatParam(*def, v));
    return *this;
  }
  Builder& toggle(std::string label, int partId, GuideTarget target, std::string off, std::string on, size_t initial) {
    GuideSlider& s = c.slider;
    s.label = std::move(label);
    s.partId = partId;
    s.target = target;
    s.values = {0.0, 1.0};
    s.texts = {std::move(off), std::move(on)};
    s.initial = initial;
    return *this;
  }
  Builder& meter(std::string label, GuideMeasure m, int partId, bool peak = false) {
    c.meter = {std::move(label), m, partId, {}, {}, peak};
    return *this;
  }
  Builder& voltmeter(std::string label, std::pair<int, int> plus, std::pair<int, int> minus) {
    c.meter = {std::move(label), GuideMeasure::Voltage, 0, plus, minus, false};
    return *this;
  }
};

const PlacedPart& partById(const Solution& s, int id) {
  return *std::find_if(s.parts.begin(), s.parts.end(), [&](const PlacedPart& p) { return p.id == id; });
}

// Najniższy punkt korpusów i zacisków, kanały przewodów leżą pod nim.
float lowestPoint(const Solution& s) {
  float lo = 0.f;
  for (const PlacedPart& p : s.parts) {
    const PartType& t = typeOf(p.type);
    lo = std::min(lo, p.pos.y - footprintHalf(t, p).y);
    for (size_t i = 0; i < t.terminals.size(); ++i) lo = std::min(lo, terminalWorldPos(p, static_cast<int>(i)).y);
  }
  return lo;
}

// Ścieżki przewodów: od zacisku w dół (zacisk z boku korpusu, najpierw krok na zewnątrz) do własnego kanału pod
// częściami, kanałem w poziomie i w górę do drugiego zacisku. Flip obraca część, więc zaciski przesuwają się z nią.
void routeWires(const std::vector<Builder::Link>& links, Solution& s, int flippedPart) {
  s.wires.clear();
  const float base = lowestPoint(s) - kChannelGap;
  int id = 200;
  for (size_t i = 0; i < links.size(); ++i) {
    Endpoint a = links[i].a, b = links[i].b;
    for (Endpoint* e : {&a, &b}) {
      if (e->partId == flippedPart && e->terminal <= 1) e->terminal = 1 - e->terminal;
    }
    const float y = base - static_cast<float>(i) * kChannelStep;
    const auto leg = [&](const Endpoint& e) {  // od zacisku do kanału
      const PlacedPart& p = partById(s, e.partId);
      const Vec2 t = terminalWorldPos(p, e.terminal);
      const float bottom = p.pos.y - footprintHalf(typeOf(p.type), p).y;
      std::vector<Vec2> pts{t};
      if (t.y > bottom + 1e-3f) {  // zacisk z boku: na zewnątrz korpusu, potem w dół
        const float x = t.x + (t.x >= p.pos.x ? kSideStep : -kSideStep);
        pts.push_back({x, t.y});
        pts.push_back({x, y});
      } else {
        pts.push_back({t.x, y});
      }
      return pts;
    };
    std::vector<Vec2> path = leg(a);
    std::vector<Vec2> back = leg(b);
    path.insert(path.end(), back.rbegin(), back.rend());
    s.wires.push_back({id++, a, b, path, 0.5});
  }
}

struct Entry {
  GuideCircuit circuit;
  std::vector<Builder::Link> links;
};

// Granice stołu: rząd części i kanały przewodów z marginesem.
Entry done(Builder& b) {
  Solution s = b.c.solution;
  routeWires(b.links, s, 0);
  Vec2 lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
  for (const PlacedPart& p : s.parts) {
    const Vec2 h = footprintHalf(typeOf(p.type), p);
    lo = {std::min(lo.x, p.pos.x - h.x), std::min(lo.y, p.pos.y - h.y)};
    hi = {std::max(hi.x, p.pos.x + h.x), std::max(hi.y, p.pos.y + h.y)};
  }
  for (const WireDef& w : s.wires) {
    for (const Vec2& q : w.path) {
      lo = {std::min(lo.x, q.x), std::min(lo.y, q.y)};
      hi = {std::max(hi.x, q.x), std::max(hi.y, q.y)};
    }
  }
  const Vec2 margin{0.04f, 0.04f};
  b.c.level.bounds = {(lo + hi) * 0.5f, (hi - lo) * 0.5f + margin};
  b.c.level.goal = {0, {b.c.level.bounds.center, {0.01f, 0.01f}}, 1.0};
  return {b.c, b.links};
}

std::vector<Entry> buildCircuits() {
  const std::vector<double> ledOhms{470.0, 680.0, 1000.0, 1500.0, 2200.0, 3300.0, 4700.0, 6800.0, 10000.0};
  const std::vector<double> volts{3.0, 6.0, 9.0, 12.0};
  const std::vector<double> amplitudes{6.0, 9.0, 12.0, 15.0, 17.0};
  // tranzystory: cały zakres w obszarze aktywnym (U_CE ≥ ok. 2 V przy R_C = 470 Ω), I_C = β·I_B
  const std::vector<double> baseOhms{56000.0, 68000.0, 82000.0, 100000.0};
  std::vector<Entry> out;
  {
    Builder b("resistor", "Akumulator 12 V → rezystor → LED");
    b.battery().part(101, "resistor", {{"resistance", 1000.0}}).part(102, "led");
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.slider("Opór", 101, "resistance", ledOhms, 2).meter("Prąd LED", GuideMeasure::Current, 102);
    out.push_back(done(b));
  }
  {
    Builder b("led", "Akumulator → rezystor 470 Ω → LED");
    b.battery(12.0).part(101, "resistor", {{"resistance", 470.0}}).part(102, "led");
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.slider("Napięcie akumulatora", 100, "voltage", volts, 3).meter("Prąd LED", GuideMeasure::Current, 102);
    out.push_back(done(b));
  }
  {
    Builder b("capacitor", "Akumulator 12 V → rezystor 1 kΩ → kondensator");
    b.battery().part(101, "resistor", {{"resistance", 1000.0}}).part(102, "capacitor", {{"capacitance", 1000.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.slider("Pojemność", 102, "capacitance", {100.0, 220.0, 470.0, 1000.0, 2200.0}, 3);
    b.voltmeter("Napięcie kondensatora", {102, 0}, {102, 1});
    b.c.plot = true;
    out.push_back(done(b));
  }
  {
    Builder b("diode_1n4007", "Akumulator 12 V → dioda → żarówka 5 W");
    b.battery().part(101, "diode_1n4007").part(102, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.toggle("Dioda", 101, GuideTarget::Flip, "w kierunku przewodzenia", "odwrotnie (zaporowo)", 0);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("zener_5v1", "Akumulator → rezystor 470 Ω → dioda Zenera (odwrotnie)");
    b.battery(12.0).part(101, "resistor", {{"resistance", 470.0}}).part(102, "zener_5v1");
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 1).ret(102, 0);
    b.slider("Napięcie akumulatora", 100, "voltage", volts, 3);
    b.voltmeter("Napięcie na diodzie", {102, 1}, {102, 0});
    out.push_back(done(b));
  }
  {
    Builder b("npn_bc547", "Akumulator 12 V: baza przez R_B, kolektor przez 470 Ω, emiter do minusa");
    b.battery().part(101, "resistor", {{"resistance", 68000.0}}).part(103, "npn_bc547");
    b.part(102, "resistor", {{"resistance", 470.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 103, 1).wire(100, 0, 102, 1).wire(102, 0, 103, 0).ret(103, 2);
    b.slider("Opór bazy R_B", 101, "resistance", baseOhms, 1);
    b.meter("Prąd kolektora", GuideMeasure::Current, 103);
    out.push_back(done(b));
  }
  {
    Builder b("pnp_bc557", "Akumulator 12 V: emiter przy plusie, baza przez R_B do minusa, kolektor przez 470 Ω");
    b.battery().part(101, "resistor", {{"resistance", 68000.0}}).part(103, "pnp_bc557");
    b.part(102, "resistor", {{"resistance", 470.0}});
    b.wire(100, 0, 103, 2).wire(103, 1, 101, 1).wire(101, 0, 100, 1).wire(103, 0, 102, 0).wire(102, 1, 100, 1);
    b.slider("Opór bazy R_B", 101, "resistance", baseOhms, 1);
    b.meter("Prąd kolektora", GuideMeasure::Current, 103);
    out.push_back(done(b));
  }
  {
    Builder b("nmos_irlz44", "Dzielnik 10 kΩ / R na bramce, żarówka 5 W w drenie");
    b.battery().part(101, "resistor", {{"resistance", 10000.0}}).part(102, "resistor", {{"resistance", 2200.0}});
    b.part(103, "nmos_irlz44").part(104, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 103, 0).wire(103, 0, 102, 1).wire(102, 0, 100, 1);
    b.wire(100, 0, 104, 0).wire(104, 1, 103, 1).ret(103, 2);
    b.slider("Opór dolny dzielnika", 102, "resistance", {1000.0, 1500.0, 2200.0, 3300.0, 4700.0, 10000.0}, 2);
    b.meter("Prąd drenu", GuideMeasure::Current, 103);
    out.push_back(done(b));
  }
  {
    Builder b("pmos_irf9540", "Źródło przy plusie, dzielnik R / 10 kΩ na bramce, żarówka 5 W w drenie");
    b.battery().part(102, "resistor", {{"resistance", 2200.0}}).part(101, "resistor", {{"resistance", 10000.0}});
    b.part(103, "pmos_irf9540").part(104, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 102, 0).wire(102, 1, 103, 0).wire(103, 0, 101, 1).wire(101, 0, 100, 1);
    b.wire(100, 0, 103, 2).wire(103, 1, 104, 0).wire(104, 1, 100, 1);
    b.slider("Opór górny dzielnika", 102, "resistance", {1000.0, 1500.0, 2200.0, 3300.0, 4700.0, 10000.0}, 2);
    b.meter("Prąd drenu", GuideMeasure::Current, 103);
    out.push_back(done(b));
  }
  {
    Builder b("regulator_7805", "Akumulator → stabilizator 7805 → rezystor 470 Ω → LED");
    b.battery().part(101, "regulator_7805").part(102, "resistor", {{"resistance", 470.0}}).part(103, "led");
    b.wire(100, 0, 101, 0).wire(101, 1, 100, 1).wire(101, 2, 102, 0).wire(102, 1, 103, 0).ret(103, 1);
    b.slider("Napięcie wejścia", 100, "voltage", volts, 3);
    b.voltmeter("Napięcie wyjścia", {101, 2}, {101, 1});
    out.push_back(done(b));
  }
  {
    Builder b("switch", "Akumulator 12 V → przełącznik → żarówka 5 W");
    b.battery().part(101, "switch").part(102, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.toggle("Przełącznik", 101, GuideTarget::Closed, "rozwarty", "zwarty", 1);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("push_button", "Akumulator 12 V → przycisk → żarówka 3 W");
    b.battery().part(101, "push_button", {{"rating", 1.0}}).part(102, "lamp", {{"power", 3.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.toggle("Przycisk", 101, GuideTarget::Press, "puszczony", "wciśnięty", 1);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("fuse", "Akumulator 12 V → bezpiecznik 0,5 A → żarówka");
    b.battery().part(101, "fuse", {{"rating", 0.5}}).part(102, "lamp", {{"power", 3.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.slider("Moc żarówki (obciążenie)", 102, "power", {3.0, 5.0, 10.0}, 0);
    b.meter("Prąd bezpiecznika", GuideMeasure::Current, 101);
    out.push_back(done(b));
  }
  {
    Builder b("jumper", "Akumulator 12 V → zworka → rezystor → LED");
    b.battery().part(101, "jumper").part(102, "resistor", {{"resistance", 1000.0}}).part(103, "led");
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).wire(102, 1, 103, 0).ret(103, 1);
    b.slider("Opór", 102, "resistance", ledOhms, 2).meter("Prąd przez zworkę", GuideMeasure::Current, 101);
    out.push_back(done(b));
  }
  {
    Builder b("relay", "Przełącznik → cewka przekaźnika; styk COM–NO → żarówka 5 W");
    b.battery().part(101, "switch").part(102, "relay").part(103, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).wire(102, 1, 100, 1).wire(100, 0, 102, 2).wire(102, 3, 103, 0).ret(103, 1);
    b.toggle("Przełącznik cewki", 101, GuideTarget::Closed, "rozwarty", "zwarty", 1);
    b.meter("Jasność żarówki", GuideMeasure::Light, 103);
    out.push_back(done(b));
  }
  {
    Builder b("contactor_12v", "Przełącznik → cewka stycznika; styk A–B → żarówka 10 W");
    b.battery().part(101, "switch").part(102, "contactor_12v").part(103, "lamp", {{"power", 10.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).wire(102, 1, 100, 1).wire(100, 0, 102, 2).wire(102, 3, 103, 0).ret(103, 1);
    b.toggle("Przełącznik cewki", 101, GuideTarget::Closed, "rozwarty", "zwarty", 1);
    b.meter("Jasność żarówki", GuideMeasure::Light, 103);
    out.push_back(done(b));
  }
  {
    Builder b("inductor", "Źródło przemienne 12 V, 50 Hz → cewka → żarówka 5 W");
    b.ac().part(101, "inductor", {{"inductance", 10.0}}).part(102, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 102, 0).ret(102, 1);
    b.slider("Indukcyjność", 101, "inductance", {10.0, 22.0, 47.0, 100.0}, 0);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("transformer", "Źródło przemienne 50 Hz (szczyt 14 V) → transformator → żarówka 24 V / 5 W");
    b.ac(14.0).part(101, "transformer", {{"ratio", 2.5}}).part(102, "lamp", {{"power", 5.0}, {"voltage", 24.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 100, 1).wire(101, 2, 102, 0).wire(101, 3, 102, 1);
    b.slider("Przekładnia 1:n", 101, "ratio", {1.0, 2.0, 2.5}, 2);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("ac_source", "Źródło przemienne 50 Hz → żarówka 5 W");
    b.ac(12.0).part(101, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).ret(101, 1);
    b.slider("Amplituda", 100, "amplitude", amplitudes, 2);
    b.meter("Jasność żarówki", GuideMeasure::Light, 101);
    out.push_back(done(b));
  }
  {
    Builder b("bridge_rectifier", "Źródło przemienne → mostek → żarówka 5 W");
    b.ac(12.0).part(101, "bridge_rectifier").part(102, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).wire(100, 1, 101, 3).wire(101, 1, 102, 0).wire(102, 1, 101, 2);
    b.slider("Amplituda", 100, "amplitude", amplitudes, 2);
    b.meter("Jasność żarówki", GuideMeasure::Light, 102);
    out.push_back(done(b));
  }
  {
    Builder b("opamp_lm358", "Wzmacniacz nieodwracający: wejście 1,1 V z dzielnika 100 kΩ / 10 kΩ, R_g = 10 kΩ");
    b.battery().part(101, "resistor", {{"resistance", 100000.0}}).part(102, "resistor", {{"resistance", 10000.0}});
    b.part(105, "opamp_lm358").part(103, "resistor", {{"resistance", 10000.0}}).part(104, "resistor", {{"resistance", 10000.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 105, 0).wire(105, 0, 102, 1).wire(102, 0, 100, 1);
    b.wire(105, 2, 103, 1).wire(103, 0, 105, 1).wire(105, 1, 104, 0).wire(104, 1, 100, 1);
    b.wire(105, 3, 100, 0).wire(105, 4, 100, 1);
    b.slider("Opór R_f", 103, "resistance", {1000.0, 2200.0, 4700.0, 10000.0, 22000.0, 47000.0}, 3);
    b.voltmeter("Napięcie wyjścia", {105, 2}, {100, 1});
    out.push_back(done(b));
  }
  {
    Builder b("comparator_lm393", "Komparator: wejście − na 6 V, wejście + z dzielnika; wyjście → 1 kΩ → LED");
    b.battery().part(101, "resistor", {{"resistance", 10000.0}}).part(102, "resistor", {{"resistance", 10000.0}});
    b.part(103, "resistor", {{"resistance", 10000.0}}).part(104, "resistor", {{"resistance", 6800.0}});
    b.part(105, "comparator_lm393").part(106, "resistor", {{"resistance", 1000.0}}).part(107, "led");
    b.wire(100, 0, 101, 0).wire(101, 1, 105, 1).wire(105, 1, 102, 1).wire(102, 0, 100, 1);
    b.wire(100, 0, 103, 0).wire(103, 1, 105, 0).wire(105, 0, 104, 0).wire(104, 1, 100, 1);
    b.wire(105, 2, 106, 0).wire(106, 1, 107, 0).wire(107, 1, 100, 1);
    b.wire(105, 3, 100, 0).wire(105, 4, 100, 1);
    b.slider("Opór dolny dzielnika +", 104, "resistance", {4700.0, 6800.0, 8200.0, 12000.0, 15000.0, 22000.0}, 1);
    b.meter("Jasność LED", GuideMeasure::Light, 107);
    out.push_back(done(b));
  }
  {
    Builder b("battery", "Akumulator → żarówka 5 W");
    b.battery().part(101, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).ret(101, 1);
    b.slider("Napięcie", 100, "voltage", volts, 3).meter("Prąd żarówki", GuideMeasure::Current, 101);
    out.push_back(done(b));
  }
  {
    Builder b("cell_aa", "Ogniwo AA 1,5 V → rezystor");
    b.part(100, "cell_aa").part(101, "resistor", {{"resistance", 47.0}});
    b.wire(100, 0, 101, 0).wire(101, 1, 100, 1);
    b.slider("Opór", 101, "resistance", {22.0, 33.0, 47.0, 68.0, 100.0, 150.0, 220.0}, 2);
    b.meter("Prąd ogniwa", GuideMeasure::Current, 101);
    out.push_back(done(b));
  }
  {
    Builder b("lamp", "Akumulator → żarówka 5 W");
    b.battery().part(101, "lamp", {{"power", 5.0}});
    b.wire(100, 0, 101, 0).ret(101, 1);
    b.slider("Napięcie", 100, "voltage", volts, 3).meter("Jasność żarówki", GuideMeasure::Light, 101);
    out.push_back(done(b));
  }
  {
    Builder b("motor_dc", "Akumulator → silnik DC bez obciążenia");
    b.battery().part(101, "motor_dc");
    b.wire(100, 0, 101, 0).ret(101, 1);
    b.slider("Napięcie", 100, "voltage", volts, 3).meter("Obroty wału", GuideMeasure::Speed, 101);
    out.push_back(done(b));
  }
  return out;
}

Solution solutionFor(const GuideCircuit& c, const std::vector<Builder::Link>& links, size_t index) {
  Solution s = c.solution;
  const GuideSlider& sl = c.slider;
  index = std::min(index, sl.values.empty() ? size_t{0} : sl.values.size() - 1);
  const double v = sl.values.empty() ? 0.0 : sl.values[index];
  int flipped = 0;
  for (PlacedPart& p : s.parts) {
    if (p.id != sl.partId) continue;
    switch (sl.target) {
      case GuideTarget::Param: p.params[sl.key] = v; break;
      case GuideTarget::Closed: p.closed = v > 0.5; break;
      case GuideTarget::Flip:
        p.rotationQuarter = v > 0.5 ? 2 : 0;
        if (v > 0.5) flipped = p.id;
        break;
      case GuideTarget::Press: break;
    }
  }
  routeWires(links, s, flipped);
  return s;
}

const std::vector<Entry>& circuits() {
  static const std::vector<Entry> all = [] {
    std::vector<Entry> v = buildCircuits();
    for (Entry& e : v) e.circuit.solution = solutionFor(e.circuit, e.links, e.circuit.slider.initial);
    return v;
  }();
  return all;
}

const Entry& entryOf(std::string_view typeId) {
  for (const Entry& e : circuits()) {
    if (e.circuit.id == typeId) return e;
  }
  throw std::out_of_range("brak obwodu poradnika: " + std::string(typeId));
}

const Entry* entryFor(const GuideCircuit& c) {
  for (const Entry& e : circuits()) {
    if (e.circuit.id == c.id) return &e;
  }
  return nullptr;
}

}  // namespace

std::vector<std::string> guideParts(std::string_view search) {
  std::vector<std::string> ids;
  for (int g = 0; g < kPartGroupCount; ++g) {
    for (const PartType& t : allPartTypes()) {
      if (t.category != PartCategory::Electric || !t.inPalette || static_cast<int>(t.group) != g) continue;
      if (partMatchesSearch(t, search)) ids.emplace_back(t.id);
    }
  }
  return ids;
}

std::span<const GuideCard> guideCards() {
  static const std::vector<GuideCard> ordered = [] {
    std::vector<GuideCard> v;
    for (const std::string& id : guideParts()) {
      const auto& table = cardTable();
      const auto it = std::find_if(table.begin(), table.end(), [&](const GuideCard& c) { return c.typeId == id; });
      if (it != table.end()) v.push_back(*it);
    }
    return v;
  }();
  return ordered;
}

const GuideCard* findGuideCard(std::string_view typeId) {
  for (const GuideCard& c : guideCards()) {
    if (c.typeId == typeId) return &c;
  }
  return nullptr;
}

const GuideCircuit& guideCircuit(std::string_view typeId) { return entryOf(typeId).circuit; }

Solution guideSolution(const GuideCircuit& c, size_t index) {
  const Entry* e = entryFor(c);
  return e == nullptr ? c.solution : solutionFor(c, e->links, index);
}

void applyGuideRuntime(const GuideCircuit& c, size_t index, sim::Simulation& sim, const SimBindings& b) {
  if (c.slider.target != GuideTarget::Press) return;
  const auto it = b.components.find(c.slider.partId);
  if (it == b.components.end()) return;
  const double v = c.slider.values[std::min(index, c.slider.values.size() - 1)];
  sim.pressButton(it->second, v > 0.5);
}

double guideMeasure(const GuideMeter& m, const sim::Simulation& sim, const SimBindings& b) {
  if (m.measure == GuideMeasure::Voltage) {
    const auto p = b.terminals.find(m.plus), n = b.terminals.find(m.minus);
    if (p == b.terminals.end() || n == b.terminals.end()) return 0.0;
    return sim.circuit().nodeVoltage(p->second) - sim.circuit().nodeVoltage(n->second);
  }
  const auto it = b.components.find(m.partId);
  if (it == b.components.end()) return 0.0;
  const sim::Readout r = sim.readout(it->second);
  switch (m.measure) {
    case GuideMeasure::Current: return std::abs(r.current) * 1000.0;
    case GuideMeasure::Light: return r.light * 100.0;
    case GuideMeasure::Speed: return std::abs(r.omega) * 60.0 / (2.0 * 3.14159265358979323846);
    case GuideMeasure::Voltage: break;
  }
  return 0.0;
}

std::string_view guideMeasureUnit(const GuideMeter& m) {
  switch (m.measure) {
    case GuideMeasure::Current: return "mA";
    case GuideMeasure::Light: return "%";
    case GuideMeasure::Voltage: return "V";
    case GuideMeasure::Speed: return "obr/min";
  }
  return "";
}

std::string guideMeasureText(const GuideMeter& m, double v) {
  int decimals = 2;
  switch (m.measure) {
    case GuideMeasure::Current: decimals = std::abs(v) >= 100.0 ? 0 : 1; break;
    case GuideMeasure::Light: decimals = 0; break;
    case GuideMeasure::Voltage: decimals = 2; break;
    case GuideMeasure::Speed: decimals = 0; break;
  }
  if (std::abs(v) < 0.5 * std::pow(10.0, -decimals)) v = 0.0;  // bez „-0,0”
  return formatDecimal(v, decimals) + " " + std::string(guideMeasureUnit(m));
}

void GuideReading::push(const GuideMeter& m, double timeS, double value) {
  if (!m.peak) {
    shown_ = value;
    return;
  }
  window_.emplace_back(timeS, value);
  while (!window_.empty() && window_.front().first < timeS - 0.1) window_.pop_front();
  shown_ = 0.0;
  for (const auto& [t, v] : window_) shown_ = std::max(shown_, std::abs(v));
}

void GuideReading::clear() {
  window_.clear();
  shown_ = 0.0;
}

}  // namespace game

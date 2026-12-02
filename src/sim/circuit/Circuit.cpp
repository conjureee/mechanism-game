// Obwód: budowa macierzy MNA, Newton, kroki czasowe.

#include "sim/circuit/Circuit.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

#include "sim/circuit/DenseLu.h"
#include "sim/circuit/Nonlinear.h"

namespace sim {

namespace {
constexpr double kMinOhms = 1e-6;   // dolna granica oporu: brak dzielenia przez zero

double finiteOr(double v, double fallback) { return std::isfinite(v) ? v : fallback; }

int findRoot(std::vector<int>& parent, int n) {
  while (parent[n] != n) n = parent[n] = parent[parent[n]];
  return n;
}
}  // namespace

NodeId Circuit::addNode() {
  voltages_.push_back(0.0);
  return static_cast<NodeId>(voltages_.size() - 1);
}

ElementId Circuit::addResistor(NodeId a, NodeId b, double ohms) {
  return addSource(a, b, 0.0, ohms);
}

ElementId Circuit::addSource(NodeId a, NodeId b, double emf, double seriesOhms) {
  elements_.push_back({a, b, std::max(seriesOhms, kMinOhms), emf});
  return {static_cast<int>(elements_.size() - 1)};
}

void Circuit::setResistance(ElementId e, double ohms) {
  elements_[e.index].ohms = std::max(ohms, kMinOhms);
}
void Circuit::setEmf(ElementId e, double emf) { elements_[e.index].emf = emf; }

ElementId Circuit::addVccs(NodeId outA, NodeId outB, NodeId ctrlA, NodeId ctrlB, double siemens) {
  Element e{outA, outB, 0.0, 0.0};
  e.kind = Kind::Vccs;
  e.ctrlA = ctrlA;
  e.ctrlB = ctrlB;
  e.gm = finiteOr(siemens, 0.0);
  elements_.push_back(e);
  return {static_cast<int>(elements_.size() - 1)};
}

void Circuit::setVccs(ElementId e, double siemens) { elements_[e.index].gm = finiteOr(siemens, 0.0); }

ElementId Circuit::addCompanion(NodeId a, NodeId b) {
  Element e{a, b, 0.0, 0.0};
  e.kind = Kind::Companion;
  elements_.push_back(e);
  return {static_cast<int>(elements_.size() - 1)};
}

void Circuit::setCompanion(ElementId e, Companion c) {
  // wartości nieskończone lub NaN z modelu nie mogą trafić do macierzy.
  elements_[e.index].comp = {std::max(finiteOr(c.g, 0.0), 0.0), finiteOr(c.i, 0.0)};
}

void Circuit::updateTopology() {
  const int n = nodeCount();
  if (topoElements_ == elements_.size() && topoNodes_ == n) return;
  topoElements_ = elements_.size();
  topoNodes_ = n;
  // Wyspy: węzły połączone wyjściem dowolnego elementu (także VCCS), prąd płynie
  // między nimi, więc wyspa potrzebuje jednego wspólnego odniesienia. Węzły
  // sterujące tylko odczytują napięcie i wysp nie łączą.
  // Skupiska: węzły połączone gałęziami R/SEM/VCVS. Napięcia w skupisku liczy się
  // względem jego reprezentanta: V_i = U_s + d_i (d_rep ≡ 0). Równanie
  // reprezentanta to suma KCL całego skupiska, w której prądy gałęzi wewnętrznych
  // znoszą się DOKŁADNIE (są pomijane, nie odejmowane). Dzięki temu wspólny
  // potencjał skupiska ze źródłem 1e6 S, połączonego z resztą tylko złączem
  // w zaporze (~1e-12 S), wyznacza wiersz bez wyrazów 1e6, bez utraty precyzji.
  std::vector<int> island(n), cluster(n);
  std::iota(island.begin(), island.end(), 0);
  std::iota(cluster.begin(), cluster.end(), 0);
  for (const Element& e : elements_) {
    island[findRoot(island, e.a)] = findRoot(island, e.b);
    if (e.kind == Kind::Branch) cluster[findRoot(cluster, e.a)] = findRoot(cluster, e.b);
  }
  rep_.resize(n);
  for (int i = 0; i < n; ++i) rep_[i] = findRoot(cluster, i);
  islandReps_.clear();
  for (int i = 0; i < n; ++i) {
    if (findRoot(island, i) == i) islandReps_.push_back(rep_[i]);
  }
}

// WZÓR: węzłowa analiza obwodów (MNA): pierwsze prawo Kirchhoffa w węzłach daje układ G * V = I
bool Circuit::solve() {
  const int n = nodeCount();
  if (n == 0) return true;
  updateTopology();
  const std::vector<int>& rep = rep_;
  std::vector<double>& g = matrix_;
  std::vector<double>& rhs = rhs_;
  g.assign(static_cast<size_t>(n) * n, 0.0);
  rhs.assign(n, 0.0);
  auto at = [&](int r, int c) -> double& { return g[static_cast<size_t>(r) * n + c]; };

  // Wyraz w·(V_p − V_q) w równaniu `row`; w jednym skupisku U_s się znosi.
  auto addDifference = [&](int row, double w, NodeId p, NodeId q) {
    if (rep[p] != rep[q]) {
      at(row, rep[p]) += w;
      at(row, rep[q]) -= w;
    }
    if (p != rep[p]) at(row, p) += w;
    if (q != rep[q]) at(row, q) -= w;
  };
  // Prąd wypływający z a, wpływający do b: I = Σ w·(V_p − V_q) + constant.
  struct Term {
    double w;
    NodeId p, q;
  };
  auto stampCurrent = [&](NodeId a, NodeId b, const Term* terms, int termCount, double constant) {
    auto toRow = [&](int row, double sign) {
      for (int k = 0; k < termCount; ++k) addDifference(row, sign * terms[k].w, terms[k].p, terms[k].q);
      rhs[row] -= sign * constant;
    };
    if (a != rep[a]) toRow(a, 1.0);
    if (b != rep[b]) toRow(b, -1.0);
    if (rep[a] != rep[b]) {  // prąd wewnątrz skupiska nie zmienia jego sumy KCL
      toRow(rep[a], 1.0);
      toRow(rep[b], -1.0);
    }
  };

  for (const Element& e : elements_) {
    Term terms[2];
    int count = 0;
    double constant = 0.0;
    switch (e.kind) {
      // WZÓR: prawo Ohma dla gałęzi ze źródłem: I = (U - E) / R
      case Kind::Branch: {  // g·(V_a − V_b − emf)
        const double cond = 1.0 / e.ohms;
        terms[count++] = {cond, e.a, e.b};
        constant = -cond * e.emf;
        break;
      }
      case Kind::Companion:  // g·(V_a − V_b) + i
        terms[count++] = {e.comp.g, e.a, e.b};
        constant = e.comp.i;
        break;
      case Kind::Vccs:
        break;
    }
    // Sterowanie: gm·(V_ctrlA − V_ctrlB) wypływa z a i wpływa do b.
    if (e.ctrlA >= 0 && e.gm != 0.0) terms[count++] = {e.gm, e.ctrlA, e.ctrlB};
    stampCurrent(e.a, e.b, terms, count, constant);
  }
  // gmin z każdego węzła do potencjału 0: prąd gmin·(U_s + d_i) w KCL węzła i w sumie skupiska.
  for (int i = 0; i < n; ++i) {
    if (i != rep[i]) {
      at(i, rep[i]) += kNodeGmin;
      at(i, i) += kNodeGmin;
      at(rep[i], i) += kNodeGmin;
    }
    at(rep[i], rep[i]) += kNodeGmin;
  }

  // Każda wyspa dostaje własny punkt odniesienia: U skupiska z korzeniem wyspy = 0.
  // Bez tego potencjał wyspy wisiałby tylko na gmin. Suma KCL wyspy jest
  // tożsamościowo zerowa (z dokładnością do gmin), więc jej równanie można zastąpić.
  for (const int r : islandReps_) {
    for (int c = 0; c < n; ++c) at(r, c) = 0.0;
    at(r, r) = 1.0;
    rhs[r] = 0.0;
  }

  // rozwiązanie z NaN/inf (np. po złym modelu zastępczym) jest odrzucane,
  // zostają poprzednie, skończone napięcia.
  if (!solveDense(g, rhs, n)) return false;
  std::vector<double>& v = solved_;
  v.resize(n);
  for (int i = 0; i < n; ++i) {
    v[i] = i == rep[i] ? rhs[i] : rhs[rep[i]] + rhs[i];
    if (!std::isfinite(v[i])) return false;
  }
  voltages_.swap(v);
  return true;
}

// WZÓR: metoda Newtona-Raphsona dla elementów nieliniowych (diody, tranzystory)
int Circuit::solveNonlinear(std::vector<NonlinearDevice*>& devices, int maxIterations) {
  maxIterations = std::max(maxIterations, 1);
  std::vector<double>& start = startVoltages_;
  start = voltages_;
  // Stemple elementów nieliniowych z poprzedniego rozwiązania (i świeże stemple liniowe tego podkroku).
  std::vector<Companion>& startComps = startComps_;
  std::vector<double>& startGains = startGains_;
  startComps.clear();
  startGains.clear();
  for (const Element& e : elements_) {
    if (e.kind == Kind::Companion) startComps.push_back(e.comp);
    if (e.kind == Kind::Vccs) startGains.push_back(e.gm);
  }
  Snapshot& firstIteration = firstIteration_;
  firstIteration.voltages.clear();
  firstIteration.comps.clear();
  firstIteration.gains.clear();
  const int first = newtonPass(devices, maxIterations, &firstIteration);
  if (first >= 0) return first;
  const auto restore = [this](const std::vector<double>& v, const std::vector<Companion>& comps,
                              const std::vector<double>& gains) {
    size_t k = 0, g = 0;
    for (Element& e : elements_) {
      if (e.kind == Kind::Companion) e.comp = comps[k++];
      if (e.kind == Kind::Vccs) e.gm = gains[g++];
    }
    voltages_ = v;
  };
  // bez zbieżności zostaje ostatnie rozwiązanie, o ile jest ograniczone i jego prądy elementów
  // spełniają KCL, z tego bilans energii. Ostatnia linearyzacja bywa jednak daleko od rozwiązania (przełączanie
  // obciążenia indukcyjnego, zasilacz na limicie): przewodności rzędu 1e10, węzły nawet na megawoltach, układ
  // równań źle uwarunkowany i KCL (a z nim bilans energii) już nie trzyma. Wtedy podkrok bierze rozwiązanie pierwszej
  // iteracji (linearyzacja w punkcie startu, dobrze uwarunkowana), a gdy i ono zawodzi, stemple sprzed wywołania.
  const auto wild = [&] {
    for (size_t n = 0; n < voltages_.size(); ++n) {
      if (!std::isfinite(voltages_[n]) || std::abs(voltages_[n] - start[n]) > kNewtonFallbackJumpV) return true;
    }
    return !kclHolds();
  };
  if (!wild()) return -1;
  if (!firstIteration.voltages.empty()) {
    restore(firstIteration.voltages, firstIteration.comps, firstIteration.gains);
    if (!wild()) return -1;
  }
  restore(start, startComps, startGains);
  solve();
  return -1;
}

// WZÓR: pierwsze prawo Kirchhoffa: suma prądów w węźle równa zero
bool Circuit::kclHolds() const {
  // suma prądów elementów w każdym węźle względem największego prądu w tym węźle (gmin węzłów pomijalne)
  std::vector<double>& sum = kclSum_;
  std::vector<double>& scale = kclScale_;
  sum.assign(voltages_.size(), 0.0);
  scale.assign(voltages_.size(), 0.0);
  for (size_t k = 0; k < elements_.size(); ++k) {
    const Element& e = elements_[k];
    const double i = current(ElementId{static_cast<int>(k)});
    sum[e.a] += i;
    sum[e.b] -= i;
    scale[e.a] = std::max(scale[e.a], std::abs(i));
    scale[e.b] = std::max(scale[e.b], std::abs(i));
  }
  for (size_t n = 0; n < sum.size(); ++n) {
    if (!(std::abs(sum[n]) <= 1e-9 + 1e-9 * scale[n])) return false;
  }
  return true;
}

int Circuit::newtonPass(std::vector<NonlinearDevice*>& devices, int maxIterations, Snapshot* first) {
  // Dwójniki zastępcze i transkonduktancje VCCS (modele tranzystorów) ostatniego rozwiązania.
  std::vector<Companion>& lastSolved = lastSolved_;
  std::vector<double>& lastGains = lastGains_;
  for (int it = 1; it <= maxIterations; ++it) {
    lastSolved.clear();
    lastGains.clear();
    for (const Element& e : elements_) {
      if (e.kind == Kind::Companion) lastSolved.push_back(e.comp);
      if (e.kind == Kind::Vccs) lastGains.push_back(e.gm);
    }
    for (NonlinearDevice* d : devices) d->stamp(*this, it == 1);
    // Odrzucone rozwiązanie zostawia stare napięcia, elementy porównałyby je
    // same ze sobą i fałszywie zgłosiły zbieżność. Liczy się jak przekroczenie limitu.
    // Nowe stemple nie pasują do starych napięć: przywracamy te, z którymi je policzono (także VCCS).
    if (!solve()) {
      size_t k = 0, g = 0;
      for (Element& e : elements_) {
        if (e.kind == Kind::Companion) e.comp = lastSolved[k++];
        if (e.kind == Kind::Vccs) e.gm = lastGains[g++];
      }
      return -1;
    }
    if (it == 1 && first != nullptr) {  // rozwiązanie pierwszej iteracji z jego stemplami (KCL dokładne)
      first->voltages = voltages_;
      first->comps.clear();
      first->gains.clear();
      for (const Element& e : elements_) {
        if (e.kind == Kind::Companion) first->comps.push_back(e.comp);
        if (e.kind == Kind::Vccs) first->gains.push_back(e.gm);
      }
    }
    // Zbieżność wymaga, by każdy element zgodził się z nowym rozwiązaniem.
    if (std::all_of(devices.begin(), devices.end(),
                    [this](const NonlinearDevice* d) { return d->converged(*this); })) {
      return it;
    }
  }
  return -1;
}

double Circuit::current(ElementId e) const {
  const Element& el = elements_[e.index];
  double i = 0.0;
  switch (el.kind) {
    case Kind::Branch:
      i = (voltages_[el.a] - voltages_[el.b] - el.emf) / el.ohms;
      break;
    case Kind::Companion:
      i = el.comp.g * (voltages_[el.a] - voltages_[el.b]) + el.comp.i;
      break;
    case Kind::Vccs:
      break;
  }
  if (el.ctrlA >= 0) i += el.gm * (voltages_[el.ctrlA] - voltages_[el.ctrlB]);
  return i;
}

double Circuit::voltageAcross(ElementId e) const {
  const Element& el = elements_[e.index];
  return voltages_[el.a] - voltages_[el.b];
}

}  // namespace sim

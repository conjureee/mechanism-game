// Dioda, Zener, LED, BJT, MOSFET: modele Newtona.

#include "sim/world/Semiconductors.h"

#include <algorithm>
#include <cmath>

namespace sim {

namespace {
// Powyżej tego wykładnika exp rośnie liniowo (ciągła pochodna), bez przepełnienia.
constexpr double kMaxExponent = 80.0;

double limitedExp(double x) {
  if (x <= kMaxExponent) return std::exp(x);
  return std::exp(kMaxExponent) * (1.0 + (x - kMaxExponent));
}
double limitedExpSlope(double x) { return std::exp(std::min(x, kMaxExponent)); }

// R_on·U_ovR·k (bezwymiarowe): kanał nasyca się przy U_DS rzędu shape·U_ov (kolano tanh).
double channelShape(const MosfetParams& p) {
  const double ratedOverdrive = std::max(kMosfetRatedGateVolts - p.thresholdV, 0.1);
  return std::max(p.onOhms * ratedOverdrive * p.k, 1e-12);
}

// Tłumienie kroku U_DS (odpowiednik limvds ze SPICE dla kanału tanh). W nasyceniu model zastępczy to samo
// źródło prądowe (g_ds ≈ 0), więc nietłumiony Newton przeskakuje między ±U i nie zbiega. Krok z nasycenia
// w stronę zera zatrzymuje się na połowie kolana (tam g_ds jest duże), a w okolicy kolana krok ma najwyżej
// dwa kolana.
double limitChannelStep(double vNew, double vOld, double knee) {
  if (!std::isfinite(vNew)) return vOld;
  if (vOld >= knee && vNew < vOld) return std::max(vNew, 0.5 * knee);
  if (vOld <= -knee && vNew > vOld) return std::min(vNew, -0.5 * knee);
  if (std::abs(vOld) < knee) return std::clamp(vNew, vOld - 2.0 * knee, vOld + 2.0 * knee);
  return vNew;
}
}  // namespace

// WZÓR: równanie Shockleya dla diody: I = I_s * (e^(U / (n*U_T)) - 1)
// Dla diody Zenera dochodzi człon przebicia przy U = -U_Z.
double diodeJunctionCurrent(const DiodeParams& p, double v) {
  const double vt = p.emission * kDiodeThermalVoltage;
  double i = p.saturationA * (limitedExp(v / vt) - 1.0);
  if (p.zenerVolts > 0.0) i -= kZenerTestCurrent * limitedExp(-(v + p.zenerVolts) / kDiodeThermalVoltage);
  return i;
}

// WZÓR: przewodność dynamiczna złącza (pochodna równania Shockleya): g = dI/dU
double diodeJunctionConductance(const DiodeParams& p, double v) {
  const double vt = p.emission * kDiodeThermalVoltage;
  double g = p.saturationA / vt * limitedExpSlope(v / vt);
  if (p.zenerVolts > 0.0) {
    g += kZenerTestCurrent / kDiodeThermalVoltage * limitedExpSlope(-(v + p.zenerVolts) / kDiodeThermalVoltage);
  }
  return g;
}

DiodeParams ledDiodeParams(const LedParams& led) {
  DiodeParams p;
  p.emission = kLedEmission;
  p.seriesOhms = led.seriesOhms;
  const double junctionVolts = led.forwardVoltage - led.nominalCurrent * led.seriesOhms;
  // WZÓR: prąd nasycenia LED z odwróconego równania Shockleya
  p.saturationA = led.nominalCurrent / std::expm1(junctionVolts / (kLedEmission * kDiodeThermalVoltage));
  p.zenerVolts = 0.0;
  p.maxTempK = led.maxTempK;
  p.heatCapacity = led.heatCapacity;
  p.coolingWPerK = led.coolingWPerK;
  return p;
}

DiodeDevice::DiodeDevice(Circuit& c, NodeId anode, NodeId cathode, const DiodeParams& p)
    : params_(p),
      anode_(anode),
      cathode_(cathode),
      internal_(c.addNode()),
      junction_(c.addCompanion(anode, internal_)),
      series_(c.addResistor(internal_, cathode, p.seriesOhms)),
      forwardVt_(p.emission * kDiodeThermalVoltage),
      forwardCrit_(junctionCriticalVoltage(p.saturationA, forwardVt_)),
      breakdownCrit_(junctionCriticalVoltage(kZenerTestCurrent, kDiodeThermalVoltage)) {}

double DiodeDevice::modelCurrent(double v) const {
  return diodeJunctionCurrent(params_, v) + junctionGminCurrent(v);
}

void DiodeDevice::stamp(Circuit& c, bool /*firstIteration*/) {
  // Każda iteracja, także pierwsza w podkroku, rusza z ostatniego rozwiązania obwodu (tłumionego względem
  // punktu linearyzacji). Po zbieżności to ten sam punkt; po wyczerpaniu limitu Newton w następnym podkroku
  // idzie dalej, zamiast zaczynać znów od tego samego punktu.
  double v = limitJunctionStep(junctionVoltage(c), vLin_, forwardVt_, forwardCrit_);
  if (params_.zenerVolts > 0.0) {  // przebicie: to samo tłumienie dla U' = −U − U_Z
    const double reverse = -v - params_.zenerVolts, reverseOld = -vLin_ - params_.zenerVolts;
    v = -params_.zenerVolts - limitJunctionStep(reverse, reverseOld, kDiodeThermalVoltage, breakdownCrit_);
  }
  vLin_ = v;
  const double g = diodeJunctionConductance(params_, v);
  const Companion model{g, diodeJunctionCurrent(params_, v) - g * v};  // bez gmin
  stampJunction(c, junction_, model);
  comp_ = {model.g + kJunctionGmin, model.i};
}

bool DiodeDevice::converged(const Circuit& c) const {
  const double v = junctionVoltage(c);
  const double iTrue = modelCurrent(v);
  const double iLin = comp_.g * v + comp_.i;
  return std::abs(v - vLin_) < 1e-6 && std::abs(iTrue - iLin) < 1e-9 + 1e-6 * std::abs(iTrue);
}

double DiodeDevice::powerW(const Circuit& c) const {
  const double v = junctionVoltage(c);
  const double i = modelCurrent(v);
  return v * i + i * i * params_.seriesOhms;
}

// --- Tranzystory ---

// WZÓR: uproszczony model kanału MOSFET: I_D = k * (U_GS - U_th)² * tanh(U_DS / (s * (U_GS - U_th)))
ChannelPoint mosfetChannel(const MosfetParams& p, double vgs, double vds) {
  const double overdrive = vgs - p.thresholdV;
  if (overdrive <= 0.0) return {0.0, 0.0, 0.0};
  const double shape = channelShape(p);
  const double t = std::tanh(vds / (shape * overdrive));
  const double sech2 = 1.0 - t * t;
  const double kv = p.k * overdrive;
  return {kv * overdrive * t, kv * sech2 / shape, 2.0 * kv * t - p.k * sech2 * vds / shape};
}

BjtDevice::BjtDevice(Circuit& c, NodeId collector, NodeId base, NodeId emitter, const BjtParams& p)
    : params_(p),
      collector_(collector),
      base_(base),
      emitter_(emitter),
      sign_(p.pnp ? -1.0 : 1.0),
      vcrit_(junctionCriticalVoltage(p.saturationA, kDiodeThermalVoltage)),
      be_(addCompanion(c, base, emitter)),
      bc_(addCompanion(c, base, collector)),
      transport_(addCompanion(c, collector, emitter)),
      gainF_(addVccs(c, collector, emitter, base, emitter)),
      gainR_(addVccs(c, collector, emitter, base, collector)) {}

// WZÓR: model Ebersa-Molla tranzystora bipolarnego (prądy złączy I_F, I_R i prąd transportu I_F - I_R)
void BjtDevice::stamp(Circuit& c, bool /*firstIteration*/) {
  // Jak DiodeDevice: każda iteracja rusza z ostatniego rozwiązania obwodu, tłumionego na obu złączach.
  const double vt = kDiodeThermalVoltage;
  const double vbe = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(emitter_));
  const double vbc = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(collector_));
  vbeLin_ = limitJunctionStep(vbe, vbeLin_, vt, vcrit_);
  vbcLin_ = limitJunctionStep(vbc, vbcLin_, vt, vcrit_);
  const double is = params_.saturationA;
  iF_ = is * (limitedExp(vbeLin_ / vt) - 1.0);
  gF_ = is / vt * limitedExpSlope(vbeLin_ / vt);
  iR_ = is * (limitedExp(vbcLin_ / vt) - 1.0);
  gR_ = is / vt * limitedExpSlope(vbcLin_ / vt);
  const double beta = std::max(params_.beta, 1e-3);
  // Wyrazy stałe w układzie NPN; w obwodzie (PNP) mnożone przez sign_, przewodności bez zmian.
  stampJunction(c, be_, {gF_ / beta, sign_ * (iF_ - gF_ * vbeLin_) / beta});
  stampJunction(c, bc_, {gR_ / kBjtReverseBeta, sign_ * (iR_ - gR_ * vbcLin_) / kBjtReverseBeta});
  c.setCompanion(transport_, {0.0, sign_ * ((iF_ - gF_ * vbeLin_) - (iR_ - gR_ * vbcLin_))});
  c.setVccs(gainF_, gF_);
  c.setVccs(gainR_, -gR_);
}

bool BjtDevice::converged(const Circuit& c) const {
  const double vt = kDiodeThermalVoltage, is = params_.saturationA;
  const double vbe = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(emitter_));
  const double vbc = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(collector_));
  const auto close = [](double iTrue, double iLin) { return std::abs(iTrue - iLin) < 1e-9 + 1e-6 * std::abs(iTrue); };
  return std::abs(vbe - vbeLin_) < 1e-6 && std::abs(vbc - vbcLin_) < 1e-6 &&
         close(is * (limitedExp(vbe / vt) - 1.0), iF_ + gF_ * (vbe - vbeLin_)) &&
         close(is * (limitedExp(vbc / vt) - 1.0), iR_ + gR_ * (vbc - vbcLin_));
}

double BjtDevice::powerW(const Circuit& c) const {
  const double vt = kDiodeThermalVoltage, is = params_.saturationA;
  const double vbe = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(emitter_));
  const double vbc = sign_ * (c.nodeVoltage(base_) - c.nodeVoltage(collector_));
  const double iF = is * (limitedExp(vbe / vt) - 1.0), iR = is * (limitedExp(vbc / vt) - 1.0);
  return vbe * (iF / params_.beta + junctionGminCurrent(vbe)) + vbc * (iR / kBjtReverseBeta + junctionGminCurrent(vbc)) +
         (vbe - vbc) * (iF - iR);
}

double BjtDevice::collectorCurrent(const Circuit& c) const {
  // transport C->E wypływa z kolektora do wnętrza, dwójnik B->C oddaje prąd do kolektora
  return c.current(transport_) + c.current(gainF_) + c.current(gainR_) - c.current(bc_);
}

MosfetDevice::MosfetDevice(Circuit& c, NodeId drain, NodeId gate, NodeId source, const MosfetParams& p)
    : params_(p),
      drain_(drain),
      gate_(gate),
      source_(source),
      sign_(p.pChannel ? -1.0 : 1.0),
      channel_(addCompanion(c, drain, source)),
      gain_(addVccs(c, drain, source, gate, source)),
      gateLeak_(addCompanion(c, gate, source)),
      body_(p.pChannel ? addCompanion(c, drain, source) : addCompanion(c, source, drain)),
      bodyAnode_(p.pChannel ? drain : source),
      bodyCathode_(p.pChannel ? source : drain),
      bodyVt_(kBodyDiode.emission * kDiodeThermalVoltage),
      bodyCrit_(junctionCriticalVoltage(kBodyDiode.saturationA, bodyVt_)) {
  c.setCompanion(gateLeak_, {kControlGmin, 0.0});
}

void MosfetDevice::stamp(Circuit& c, bool /*firstIteration*/) {
  // Jak DiodeDevice: każda iteracja rusza z ostatniego rozwiązania obwodu. U_GS bez tłumienia (prąd kwadratowy,
  // ograniczony), U_DS tłumione wokół kolana tanh.
  vgsLin_ = sign_ * (c.nodeVoltage(gate_) - c.nodeVoltage(source_));
  const double vds = sign_ * (c.nodeVoltage(drain_) - c.nodeVoltage(source_));
  const double overdrive = vgsLin_ - params_.thresholdV;
  vdsLin_ = overdrive > 0.0 ? limitChannelStep(vds, vdsLin_, channelShape(params_) * overdrive) : vds;
  lin_ = mosfetChannel(params_, vgsLin_, vdsLin_);
  const double constant = lin_.current - lin_.gds * vdsLin_ - lin_.gm * vgsLin_;
  stampJunction(c, channel_, {lin_.gds, sign_ * constant});  // gmin dren-źródło jak w złączu
  c.setVccs(gain_, lin_.gm);
  c.setCompanion(gateLeak_, {kControlGmin, 0.0});
  bodyLin_ = limitJunctionStep(c.nodeVoltage(bodyAnode_) - c.nodeVoltage(bodyCathode_), bodyLin_, bodyVt_, bodyCrit_);
  const double g = diodeJunctionConductance(kBodyDiode, bodyLin_);
  bodyComp_ = {g, diodeJunctionCurrent(kBodyDiode, bodyLin_) - g * bodyLin_};
  stampJunction(c, body_, bodyComp_);
}

bool MosfetDevice::converged(const Circuit& c) const {
  const double vgs = sign_ * (c.nodeVoltage(gate_) - c.nodeVoltage(source_));
  const double vds = sign_ * (c.nodeVoltage(drain_) - c.nodeVoltage(source_));
  const double iTrue = mosfetChannel(params_, vgs, vds).current;
  const double iLin = lin_.current + lin_.gds * (vds - vdsLin_) + lin_.gm * (vgs - vgsLin_);
  const double vBody = c.nodeVoltage(bodyAnode_) - c.nodeVoltage(bodyCathode_);
  const double bodyTrue = diodeJunctionCurrent(kBodyDiode, vBody);
  const double bodyLin = bodyComp_.g * vBody + bodyComp_.i;
  return std::abs(vgs - vgsLin_) < 1e-6 && std::abs(vds - vdsLin_) < 1e-6 &&
         std::abs(iTrue - iLin) < 1e-9 + 1e-6 * std::abs(iTrue) && std::abs(vBody - bodyLin_) < 1e-6 &&
         std::abs(bodyTrue - bodyLin) < 1e-9 + 1e-6 * std::abs(bodyTrue);
}

double MosfetDevice::powerW(const Circuit& c) const {
  const double vgs = sign_ * (c.nodeVoltage(gate_) - c.nodeVoltage(source_));
  const double vds = sign_ * (c.nodeVoltage(drain_) - c.nodeVoltage(source_));
  const double vBody = c.nodeVoltage(bodyAnode_) - c.nodeVoltage(bodyCathode_);
  const double vGate = c.nodeVoltage(gate_) - c.nodeVoltage(source_);
  return vds * (mosfetChannel(params_, vgs, vds).current + junctionGminCurrent(vds)) + kControlGmin * vGate * vGate +
         vBody * (diodeJunctionCurrent(kBodyDiode, vBody) + junctionGminCurrent(vBody));
}

double MosfetDevice::drainCurrent(const Circuit& c) const {
  // dioda pasożytnicza: w kanale N oddaje prąd do drenu (S->D), w kanale P pobiera go z drenu (D->S)
  const double body = bodyAnode_ == drain_ ? c.current(body_) : -c.current(body_);
  return c.current(channel_) + c.current(gain_) + body;
}

}  // namespace sim

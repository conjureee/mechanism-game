// Uruchamianie poziomu z wariantami i ocena wyniku.

#include "game/Runner.h"

#include <algorithm>

#include "core/Format.h"
#include "game/Goal.h"
#include "game/LevelIo.h"
#include "game/PartCatalog.h"
#include "game/Validate.h"

namespace game {

double solutionCost(const Solution& solution) {
  double cost = 0.0;
  for (const PlacedPart& p : solution.parts) {
    if (const PartType* type = findPartType(p.type)) cost += partPrice(*type, p);
  }
  for (const WireDef& w : solution.wires) cost += wireLength(w) * wirePricePerM(w.crossSectionMm2);
  cost += kJointPriceZl * static_cast<double>(solution.joints.size());
  return cost;
}

Level levelForVariant(const Level& level, const LevelVariant& variant) {
  Level v = level;
  v.variants.clear();
  if (variant.buttonPresses) v.buttonPresses = *variant.buttonPresses;
  if (variant.sourceSchedule) v.sourceSchedule = *variant.sourceSchedule;
  for (PlacedPart& p : v.fixedParts) {
    if (const auto it = variant.params.find(p.id); it != variant.params.end()) {
      for (const auto& [key, value] : it->second) p.params[key] = value;
    }
  }
  return v;
}

namespace {

RunResult runSingle(const Level& level, const Solution& solution, const StepObserver& onStep) {
  RunResult result;
  result.costZl = solutionCost(solution);
  result.partCount = static_cast<int>(solution.parts.size());

  const std::vector<std::string> errors = validate(level, solution);
  if (!errors.empty()) {
    result.failReason = "niepoprawne rozwiązanie: " + errors.front();
    return result;
  }

  SimBindings bindings;
  auto sim = buildSimulation(level, solution, bindings);
  GoalTracker goal;
  while (sim->time() < level.timeLimitS - 1e-9 && !goal.achieved() && !goal.failed()) {
    sim->step();
    goal.update(level, *sim, bindings);
    if (onStep) onStep(*sim, bindings);
  }
  result.success = goal.achieved();
  result.timeS = goal.achieved() ? goal.achievedAtS() : sim->time();
  result.energyJ = sim->energy().sourceJ;
  if (goal.failed()) {
    result.failReason = goal.failReason();
  } else if (!result.success) {
    result.failReason = "przekroczony czas";
  }
  return result;
}

}  // namespace

struct VariantChecker::Run {
  std::string name;
  Level level;
  SimBindings bindings;
  std::unique_ptr<sim::Simulation> sim;
  GoalTracker goal;
};

VariantChecker::VariantChecker(const Level& level, const Solution& solution) : level_(level), solution_(solution) {}
VariantChecker::~VariantChecker() = default;

bool VariantChecker::step(int maxSteps) {
  int budget = std::max(1, maxSteps);
  while (budget > 0 && !done()) {
    if (!current_) {  // następny wariant: walidacja i montaż jak w runSingle
      const LevelVariant& v = level_.variants[next_++];
      auto run = std::make_unique<Run>();
      run->name = v.name;
      run->level = levelForVariant(level_, v);
      const std::vector<std::string> errors = validate(run->level, solution_);
      if (!errors.empty()) {
        outcomes_.push_back({v.name, false, "niepoprawne rozwiązanie: " + errors.front()});
        continue;
      }
      run->sim = buildSimulation(run->level, solution_, run->bindings);
      current_ = std::move(run);
    }
    Run& r = *current_;
    while (budget > 0 && r.sim->time() < r.level.timeLimitS - 1e-9 && !r.goal.achieved() && !r.goal.failed()) {
      r.sim->step();
      r.goal.update(r.level, *r.sim, r.bindings);
      --budget;
    }
    if (r.sim->time() < r.level.timeLimitS - 1e-9 && !r.goal.achieved() && !r.goal.failed()) break;
    const bool success = r.goal.achieved();
    outcomes_.push_back({r.name, success, r.goal.failed() ? r.goal.failReason() : success ? "" : "przekroczony czas"});
    current_.reset();
  }
  return done();
}

std::vector<VariantOutcome> runVariants(const Level& level, const Solution& solution) {
  std::vector<VariantOutcome> outcomes;
  for (const LevelVariant& v : level.variants) {
    const RunResult r = runSingle(levelForVariant(level, v), solution, {});
    outcomes.push_back({v.name, r.success, r.failReason});
  }
  return outcomes;
}

RunResult runLevel(const Level& level, const Solution& solution, const StepObserver& onStep) {
  RunResult result = runSingle(level, solution, onStep);
  if (level.variants.empty() || result.failReason.rfind("niepoprawne", 0) == 0) return result;
  result.variants.push_back({"podstawowy", result.success, result.failReason});
  for (const VariantOutcome& v : runVariants(level, solution)) result.variants.push_back(v);
  for (const VariantOutcome& v : result.variants) {
    if (v.success) continue;
    if (result.success || v.name != "podstawowy") {
      result.failReason = "wariant „" + v.name + "”: " + v.failReason;
    }
    result.success = false;
    break;
  }
  return result;
}

}  // namespace game

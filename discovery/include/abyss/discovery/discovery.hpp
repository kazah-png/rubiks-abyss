// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Automated computational discovery.
//
// This is deliberately a *workflow*, not an oracle. It provides:
//
//   * a catalogue of hypotheses about the cube that can be decided by
//     computation over sampled states or by exhaustive enumeration;
//   * a candidate generator that proposes simple invariants which the engine
//     then tries to falsify;
//   * a classification of every outcome into the evidence ladder
//     observation < computational check < formal proof, with explicit
//     falsification records.
//
// Nothing produced here is claimed to be a theorem. A hypothesis either survives
// the sampled test (and is reported as computationally supported), is
// falsified by an explicit counter-example, or is left as a conjecture when the
// available computation cannot decide it.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/json.hpp"

namespace abyss::discovery {

//! The evidence ladder. Ordering matters: later entries are stronger.
enum class Evidence {
    Observation = 0,         //!< recorded data without a property claim
    ComputationalCheck = 1,  //!< property tested over a sampled or exhaustive domain
    FormalProof = 2,         //!< proved in the Lean development (prover/)
};

std::string to_string(Evidence evidence);

//! One hypothesis and the exact procedure that decides it.
struct Hypothesis {
    std::string id;
    std::string statement;
    std::string domain;  //!< "group" | "search" | "heuristic" | "sampling"
    std::string procedure;
};

//! Outcome of evaluating a hypothesis.
struct HypothesisResult {
    std::string id;
    std::string statement;
    Evidence evidence = Evidence::Observation;
    bool supported = false;  //!< no counter-example found inside the tested domain
    bool falsified = false;  //!< a counter-example was found
    std::uint64_t samples = 0;
    std::string summary;
    json::Value data = json::Value::object();  //!< measurements, counter-example, statistics

    json::Value to_json() const;
};

//! A candidate invariant proposed by the generator before it is tested.
struct CandidateInvariant {
    std::string name;
    std::string expression;  //!< human-readable description of the quantity
    int modulus = 0;         //!< the modulus under test
    std::string expected;    //!< the value the generator expects for legal positions
};

//! Runs the built-in catalogue. Deterministic for a given seed.
class DiscoveryEngine {
public:
    explicit DiscoveryEngine(std::string seed = "abyss-discovery") : seed_(std::move(seed)) {}

    [[nodiscard]] const std::vector<Hypothesis>& catalogue() const;
    //! Evaluates one hypothesis by id ("" or "all" runs every entry).
    [[nodiscard]] std::vector<HypothesisResult> evaluate_all(std::size_t samples) const;
    [[nodiscard]] HypothesisResult evaluate(const std::string& id, std::size_t samples) const;

    //! Proposes simple invariants and tests them over the sampled domain.
    [[nodiscard]] json::Value generate_and_test_candidates(std::size_t samples) const;

private:
    std::string seed_;
};

}  // namespace abyss::discovery

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/heuristics.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include "abyss/algorithms/search.hpp"
#include "abyss/core/geometry.hpp"
#include "abyss/core/invariants.hpp"

namespace abyss::algorithms {
namespace {

constexpr std::uint8_t kUnknown = 0xFF;

std::uint32_t falling(std::uint32_t n, std::uint32_t k) {
    if (k > n) {
        return 0;
    }
    std::uint32_t result = 1;
    for (std::uint32_t i = 0; i < k; ++i) {
        result *= (n - i);
    }
    return result;
}

std::array<std::uint8_t, 12> inverse_permutation(const std::array<std::uint8_t, 12>& permutation) {
    std::array<std::uint8_t, 12> inverse{};
    for (std::size_t i = 0; i < permutation.size(); ++i) {
        inverse[permutation[i]] = static_cast<std::uint8_t>(i);
    }
    return inverse;
}

std::array<std::uint8_t, 8> inverse_permutation8(const std::array<std::uint8_t, 8>& permutation) {
    std::array<std::uint8_t, 8> inverse{};
    for (std::size_t i = 0; i < permutation.size(); ++i) {
        inverse[permutation[i]] = static_cast<std::uint8_t>(i);
    }
    return inverse;
}

}  // namespace

// ---------------------------------------------------------------------------
// MisplacedCubiesHeuristic
// ---------------------------------------------------------------------------

std::uint8_t MisplacedCubiesHeuristic::estimate(const core::CubieCube& cube) const {
    int misplaced_corners = 0;
    for (std::size_t i = 0; i < core::kCornerCount; ++i) {
        if (cube.cp[i] != i || cube.co[i] != 0) {
            ++misplaced_corners;
        }
    }
    int misplaced_edges = 0;
    for (std::size_t i = 0; i < core::kEdgeCount; ++i) {
        if (cube.ep[i] != i || cube.eo[i] != 0) {
            ++misplaced_edges;
        }
    }
    // Every HTM face turn changes exactly four corner and four edge
    // positions, including any associated orientation changes. Each
    // count can therefore decrease by at most four in one move.
    return static_cast<std::uint8_t>(std::max((misplaced_corners + 3) / 4, (misplaced_edges + 3) / 4));
}

const HeuristicInfo& MisplacedCubiesHeuristic::info() const {
    static const HeuristicInfo info{.name = "misplaced-cubies",
                                    .admissible = true,
                                    .consistent = true,
                                    .max_value = 3,
                                    .memory_bytes = 0,
                                    .notes =
                                        "max(ceil(misplaced corners / 4), ceil(misplaced edges / 4)); a face turn "
                                        "affects at most four of each."};
    return info;
}

// ---------------------------------------------------------------------------
// OrientationHeuristic
// ---------------------------------------------------------------------------

std::uint8_t OrientationHeuristic::estimate(const core::CubieCube& cube) const {
    int twisted = 0;
    for (const std::uint8_t twist : cube.co) {
        if (twist != 0) {
            ++twisted;
        }
    }
    int flipped = 0;
    for (const std::uint8_t flip : cube.eo) {
        if (flip != 0) {
            ++flipped;
        }
    }
    // The same support bound applies to each orientation count, even
    // when a move changes permutations and orientations together.
    return static_cast<std::uint8_t>(std::max((twisted + 3) / 4, (flipped + 3) / 4));
}

const HeuristicInfo& OrientationHeuristic::info() const {
    static const HeuristicInfo info{.name = "orientation",
                                    .admissible = true,
                                    .consistent = true,
                                    .max_value = 3,
                                    .memory_bytes = 0,
                                    .notes =
                                        "max(ceil(twisted corners / 4), ceil(flipped edges / 4)); a face turn "
                                        "affects at most four of each."};
    return info;
}

// ---------------------------------------------------------------------------
// CubieSubsetDatabase
// ---------------------------------------------------------------------------

CubieSubsetDatabase::CubieSubsetDatabase(Family family, std::uint32_t subset_size, std::vector<std::uint8_t> table)
    : family_(family), subset_size_(subset_size), table_(std::move(table)) {
    const std::uint32_t slots = family == Family::Corners ? 8 : 12;
    position_block_ = falling(slots, subset_size_);
    orientation_block_ = family == Family::Corners ? [&] {
        std::uint32_t value = 1;
        for (std::uint32_t i = 0; i < subset_size_; ++i)
            value *= 3;
        return value;
    }()
                                                   : (1U << subset_size_);
    state_count_ = position_block_ * orientation_block_;

    info_.name = family == Family::Corners ? "corner-pdb-" + std::to_string(subset_size_)
                                           : "edge-pdb-" + std::to_string(subset_size_);
    info_.admissible = true;
    info_.consistent = true;
    info_.memory_bytes = table_.size();
    info_.notes = family == Family::Corners ? "Exact distance in the projection onto the first " +
                                                  std::to_string(subset_size_) + " corners (positions + twists)."
                                            : "Exact distance in the projection onto the first " +
                                                  std::to_string(subset_size_) + " edges (positions + flips).";
}

std::uint32_t CubieSubsetDatabase::encode(const core::CubieCube& cube) const noexcept {
    const auto& positions = family_ == Family::Corners ? std::span<const std::uint8_t>(cube.cp.data(), cube.cp.size())
                                                       : std::span<const std::uint8_t>(cube.ep.data(), cube.ep.size());
    std::array<std::uint8_t, 8> where{};
    for (std::uint32_t c = 0; c < subset_size_; ++c) {
        for (std::size_t p = 0; p < positions.size(); ++p) {
            if (positions[p] == c) {
                where[c] = static_cast<std::uint8_t>(p);
            }
        }
    }
    // Lehmer rank of the injection: at step c, count the still-free slots below
    // the slot chosen for cubie c. This is the exact inverse of decode().
    std::uint32_t permutation_rank = 0;
    const std::uint32_t slots = static_cast<std::uint32_t>(positions.size());
    std::array<bool, 256> used{};
    for (std::uint32_t c = 0; c < subset_size_; ++c) {
        std::uint32_t free_before = 0;
        for (std::uint32_t slot = 0; slot < where[c]; ++slot) {
            if (!used[slot]) {
                ++free_before;
            }
        }
        permutation_rank += free_before * falling(slots - c - 1, subset_size_ - c - 1);
        used[where[c]] = true;
    }
    std::uint32_t orientation_code = 0;
    if (family_ == Family::Corners) {
        for (std::uint32_t c = 0; c < subset_size_; ++c) {
            orientation_code = orientation_code * 3 + (cube.co[where[c]] % 3);
        }
    } else {
        for (std::uint32_t c = 0; c < subset_size_; ++c) {
            orientation_code = orientation_code * 2 + (cube.eo[where[c]] % 2);
        }
    }
    return permutation_rank * orientation_block_ + orientation_code;
}

void CubieSubsetDatabase::decode(std::uint32_t index, core::CubieCube& cube) const noexcept {
    const std::uint32_t slots = family_ == Family::Corners ? 8 : 12;
    std::uint32_t permutation_rank = index / orientation_block_;
    std::uint32_t orientation_code = index % orientation_block_;

    std::array<std::uint8_t, 8> where{};
    for (std::uint32_t c = 0; c < subset_size_; ++c) {
        const std::uint32_t block = falling(slots - c - 1, subset_size_ - c - 1);
        const std::uint32_t pick = permutation_rank / block;
        permutation_rank %= block;
        std::array<bool, 256> used{};
        for (std::uint32_t previous = 0; previous < c; ++previous) {
            used[where[previous]] = true;
        }
        std::uint32_t seen = 0;
        for (std::uint32_t slot = 0; slot < slots; ++slot) {
            if (used[slot]) {
                continue;
            }
            if (seen == pick) {
                where[c] = static_cast<std::uint8_t>(slot);
                break;
            }
            ++seen;
        }
    }
    std::array<std::uint8_t, 8> orientation{};
    if (family_ == Family::Corners) {
        for (std::uint32_t c = subset_size_; c-- > 0;) {
            orientation[c] = static_cast<std::uint8_t>(orientation_code % 3);
            orientation_code /= 3;
        }
    } else {
        for (std::uint32_t c = subset_size_; c-- > 0;) {
            orientation[c] = static_cast<std::uint8_t>(orientation_code % 2);
            orientation_code /= 2;
        }
    }
    // Fill the representative cube: selected cubies at their projected slots, the
    // remaining cubies take the remaining slots in order.
    cube = core::CubieCube::solved();
    std::array<bool, 256> occupied{};
    for (std::uint32_t c = 0; c < subset_size_; ++c) {
        occupied[where[c]] = true;
        if (family_ == Family::Corners) {
            cube.cp[where[c]] = static_cast<std::uint8_t>(c);
            cube.co[where[c]] = orientation[c];
        } else {
            cube.ep[where[c]] = static_cast<std::uint8_t>(c);
            cube.eo[where[c]] = orientation[c];
        }
    }
    // Two separate loops so the index bounds are explicit (and provable by the
    // compiler): corner slots are [0,8), edge slots are [0,12).
    std::uint8_t next = static_cast<std::uint8_t>(subset_size_);
    if (family_ == Family::Corners) {
        for (std::size_t slot = 0; slot < core::kCornerCount; ++slot) {
            if (!occupied[slot]) {
                cube.cp[slot] = next++;
            }
        }
    } else {
        for (std::size_t slot = 0; slot < core::kEdgeCount; ++slot) {
            if (!occupied[slot]) {
                cube.ep[slot] = next++;
            }
        }
    }
}

std::shared_ptr<CubieSubsetDatabase> CubieSubsetDatabase::build(Family family, std::uint32_t subset_size) {
    const std::uint32_t limit = family == Family::Corners ? 5 : 5;
    const std::uint32_t slots = family == Family::Corners ? 8 : 12;
    if (subset_size == 0 || subset_size > limit || subset_size > slots) {
        throw std::invalid_argument("CubieSubsetDatabase: subset size must be between 1 and 5");
    }

    const std::uint32_t orientation_states = family == Family::Corners ? [&] {
        std::uint32_t value = 1;
        for (std::uint32_t i = 0; i < subset_size; ++i)
            value *= 3;
        return value;
    }()
                                                                       : (1U << subset_size);
    const std::uint32_t total = falling(slots, subset_size) * orientation_states;

    // A shared object is used as scratch during the build so encoding/decoding
    // logic lives in exactly one place.
    auto database = std::shared_ptr<CubieSubsetDatabase>(
        new CubieSubsetDatabase(family, subset_size, std::vector<std::uint8_t>(total, kUnknown)));

    const auto& cubie_tables = core::CubieMoveTables::instance();
    std::array<std::array<std::uint8_t, 8>, core::kMoveCount> inverse_corner{};
    std::array<std::array<std::uint8_t, 12>, core::kMoveCount> inverse_edge{};
    for (std::size_t m = 0; m < core::kMoveCount; ++m) {
        inverse_corner[m] = inverse_permutation8(cubie_tables.corner_perm[m]);
        inverse_edge[m] = inverse_permutation(cubie_tables.edge_perm[m]);
    }

    auto& table = database->table_;
    table[0] = 0;
    std::vector<std::uint32_t> frontier{0};
    std::vector<std::uint32_t> next;
    std::uint32_t depth = 0;

    core::CubieCube representative;
    while (!frontier.empty()) {
        next.clear();
        ++depth;
        for (const std::uint32_t state : frontier) {
            database->decode(state, representative);
            std::array<std::uint8_t, 8> where{};
            std::array<std::uint8_t, 8> orientation{};
            const auto& positions =
                family == Family::Corners
                    ? std::span<const std::uint8_t>(representative.cp.data(), representative.cp.size())
                    : std::span<const std::uint8_t>(representative.ep.data(), representative.ep.size());
            for (std::uint32_t c = 0; c < subset_size; ++c) {
                for (std::size_t p = 0; p < positions.size(); ++p) {
                    if (positions[p] == c) {
                        where[c] = static_cast<std::uint8_t>(p);
                        orientation[c] = family == Family::Corners ? representative.co[p] : representative.eo[p];
                    }
                }
            }
            for (std::size_t m = 0; m < core::kMoveCount; ++m) {
                std::array<std::uint8_t, 8> next_where{};
                std::array<std::uint8_t, 8> next_orientation{};
                for (std::uint32_t c = 0; c < subset_size; ++c) {
                    const std::uint8_t destination =
                        family == Family::Corners ? inverse_corner[m][where[c]] : inverse_edge[m][where[c]];
                    next_where[c] = destination;
                    if (family == Family::Corners) {
                        next_orientation[c] =
                            static_cast<std::uint8_t>((orientation[c] + cubie_tables.corner_ori[m][destination]) % 3);
                    } else {
                        next_orientation[c] =
                            static_cast<std::uint8_t>((orientation[c] + cubie_tables.edge_ori[m][destination]) % 2);
                    }
                }
                core::CubieCube successor = core::CubieCube::solved();
                std::array<bool, 256> occupied{};
                for (std::uint32_t c = 0; c < subset_size; ++c) {
                    occupied[next_where[c]] = true;
                    if (family == Family::Corners) {
                        successor.cp[next_where[c]] = static_cast<std::uint8_t>(c);
                        successor.co[next_where[c]] = next_orientation[c];
                    } else {
                        successor.ep[next_where[c]] = static_cast<std::uint8_t>(c);
                        successor.eo[next_where[c]] = next_orientation[c];
                    }
                }
                std::uint8_t filler = static_cast<std::uint8_t>(subset_size);
                if (family == Family::Corners) {
                    for (std::size_t slot = 0; slot < core::kCornerCount; ++slot) {
                        if (!occupied[slot]) {
                            successor.cp[slot] = filler++;
                        }
                    }
                } else {
                    for (std::size_t slot = 0; slot < core::kEdgeCount; ++slot) {
                        if (!occupied[slot]) {
                            successor.ep[slot] = filler++;
                        }
                    }
                }
                (void)slots;
                const std::uint32_t index = database->encode(successor);
                if (table[index] == kUnknown) {
                    table[index] = static_cast<std::uint8_t>(depth);
                    next.push_back(index);
                }
            }
        }
        frontier.swap(next);
    }
    database->finalize_info();
    return database;
}

void CubieSubsetDatabase::finalize_info() {
    info_.max_value = 0;
    for (const std::uint8_t value : table_) {
        if (value != kUnknown) {
            info_.max_value = std::max<std::uint32_t>(info_.max_value, value);
        }
    }
}

std::uint8_t CubieSubsetDatabase::estimate(const core::CubieCube& cube) const {
    return table_[encode(cube)];
}

const HeuristicInfo& CubieSubsetDatabase::info() const {
    return info_;
}

double CubieSubsetDatabase::coverage() const noexcept {
    const auto known =
        std::count_if(table_.begin(), table_.end(), [](std::uint8_t value) { return value != kUnknown; });
    return static_cast<double>(known) / static_cast<double>(table_.size());
}

// ---------------------------------------------------------------------------
// MaxHeuristic
// ---------------------------------------------------------------------------

MaxHeuristic::MaxHeuristic(std::vector<std::shared_ptr<const Heuristic>> parts) : parts_(std::move(parts)) {
    info_.name = "max(";
    info_.admissible = true;
    info_.consistent = true;
    info_.max_value = 0;
    bool first = true;
    for (const auto& part : parts_) {
        if (!first) {
            info_.name += ",";
        }
        info_.name += part->info().name;
        info_.admissible = info_.admissible && part->info().admissible;
        info_.consistent = info_.consistent && part->info().consistent;
        info_.max_value = std::max(info_.max_value, part->info().max_value);
        info_.memory_bytes += part->info().memory_bytes;
        first = false;
    }
    info_.name += ")";
    info_.notes = "Component-wise maximum; admissible only if every component is.";
}

std::uint8_t MaxHeuristic::estimate(const core::CubieCube& cube) const {
    std::uint8_t best = 0;
    for (const auto& part : parts_) {
        best = std::max(best, part->estimate(cube));
    }
    return best;
}

const HeuristicInfo& MaxHeuristic::info() const {
    return info_;
}

// ---------------------------------------------------------------------------
// CachedHeuristic
// ---------------------------------------------------------------------------

CachedHeuristic::CachedHeuristic(std::shared_ptr<const Heuristic> inner, std::size_t capacity)
    : inner_(std::move(inner)), capacity_(capacity), info_(inner_->info()) {
    info_.name = "cached(" + info_.name + ")";
    info_.notes += " Memoised by exact cube equality, with arbitrary eviction; capacity " + std::to_string(capacity_) +
                   " (zero disables storage).";
}

std::uint8_t CachedHeuristic::estimate(const core::CubieCube& cube) const {
    const auto found = cache_.find(cube);
    if (found != cache_.end()) {
        ++hits_;
        return found->second;
    }
    ++misses_;
    const std::uint8_t value = inner_->estimate(cube);
    if (capacity_ != 0) {
        if (cache_.size() >= capacity_) {
            cache_.erase(cache_.begin());
        }
        cache_.emplace(cube, value);
    }
    return value;
}

const HeuristicInfo& CachedHeuristic::info() const {
    return info_;
}

// ---------------------------------------------------------------------------
// Default stack
// ---------------------------------------------------------------------------

std::shared_ptr<const Heuristic> default_heuristic(const std::string& table_cache_dir) {
    (void)table_cache_dir;  // pattern databases are rebuilt in memory; see docs/performance/tables.md
    static std::mutex mutex;
    static std::shared_ptr<const Heuristic> cached;
    std::lock_guard<std::mutex> lock(mutex);
    if (!cached) {
        // 4 corners (136k states) and 4 edges (190k states): about 0.5 s to build,
        // which keeps the default solver stack responsive. Larger databases are
        // available through CubieSubsetDatabase::build directly (see benchmarks).
        auto corners = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, 4);
        auto edges = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Edges, 4);
        cached = std::make_shared<MaxHeuristic>(
            std::vector<std::shared_ptr<const Heuristic>>{std::move(corners), std::move(edges)});
    }
    return cached;
}

json::Value describe(const Heuristic& heuristic) {
    const auto& info = heuristic.info();
    json::Value value = json::Value::object();
    value["name"] = info.name;
    value["admissible"] = info.admissible;
    value["consistent"] = info.consistent;
    value["max_value"] = static_cast<std::size_t>(info.max_value);
    value["memory_bytes"] = static_cast<std::size_t>(info.memory_bytes);
    value["notes"] = info.notes;
    return value;
}

}  // namespace abyss::algorithms

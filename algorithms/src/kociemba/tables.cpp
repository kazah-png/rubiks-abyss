// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/kociemba/tables.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <vector>

#include "abyss/algorithms/search.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"

namespace abyss::algorithms::kociemba {
namespace {

constexpr std::uint8_t kUnvisited = 0xFF;

//! Fills a distance table by breadth-first search from `start` in a product space.
//! `neighbour` receives (state, emit) and calls emit(next_state) for each successor.
template <typename Neighbour>
void bfs_fill(std::vector<std::uint8_t>& table,
              std::uint32_t start,
              std::uint32_t expected_size,
              Neighbour&& neighbour) {
    table.assign(expected_size, kUnvisited);
    table[start] = 0;
    std::vector<std::uint32_t> frontier{start};
    std::vector<std::uint32_t> next;
    std::uint32_t depth = 0;
    while (!frontier.empty()) {
        next.clear();
        ++depth;
        for (const std::uint32_t state : frontier) {
            neighbour(state, [&](std::uint32_t successor) {
                if (table[successor] == kUnvisited) {
                    table[successor] = static_cast<std::uint8_t>(depth);
                    next.push_back(successor);
                }
            });
        }
        frontier.swap(next);
    }
}

void build_pruning_twist_flip(PruningTables& pruning, const MoveTables& moves) {
    bfs_fill(pruning.twist_flip,
             0,
             static_cast<std::uint32_t>(kTwistCount * kFlipCount),
             [&](std::uint32_t state, const auto& emit) {
                 const std::uint32_t twist = state / kFlipCount;
                 const std::uint32_t flip = state % kFlipCount;
                 for (std::size_t m = 0; m < core::kMoveCount; ++m) {
                     emit(static_cast<std::uint32_t>(static_cast<std::uint32_t>(moves.twist[m][twist]) * kFlipCount) +
                          moves.flip[m][flip]);
                 }
             });
}

void build_pruning_twist_slice(PruningTables& pruning, const MoveTables& moves) {
    bfs_fill(pruning.twist_slice,
             0,
             static_cast<std::uint32_t>(kTwistCount * kSliceCount),
             [&](std::uint32_t state, const auto& emit) {
                 const std::uint32_t twist = state / kSliceCount;
                 const std::uint32_t slice = state % kSliceCount;
                 for (std::size_t m = 0; m < core::kMoveCount; ++m) {
                     emit(static_cast<std::uint32_t>(static_cast<std::uint32_t>(moves.twist[m][twist]) * kSliceCount) +
                          moves.slice[m][slice]);
                 }
             });
}

void build_pruning_corner_slice(PruningTables& pruning, const MoveTables& moves) {
    bfs_fill(pruning.corner_slice,
             0,
             static_cast<std::uint32_t>(kCornerPermCount * kSlicePermCount),
             [&](std::uint32_t state, const auto& emit) {
                 const std::uint32_t corner = state / kSlicePermCount;
                 const std::uint32_t slice = state % kSlicePermCount;
                 for (std::size_t m = 0; m < kPhase2Moves.size(); ++m) {
                     emit(static_cast<std::uint32_t>(static_cast<std::uint32_t>(moves.corner_perm[m][corner]) *
                                                     kSlicePermCount) +
                          moves.slice_perm[m][slice]);
                 }
             });
}

void build_pruning_edge_slice(PruningTables& pruning, const MoveTables& moves) {
    bfs_fill(pruning.edge_slice,
             0,
             static_cast<std::uint32_t>(kEdgePermCount * kSlicePermCount),
             [&](std::uint32_t state, const auto& emit) {
                 const std::uint32_t edge = state / kSlicePermCount;
                 const std::uint32_t slice = state % kSlicePermCount;
                 for (std::size_t m = 0; m < kPhase2Moves.size(); ++m) {
                     emit(static_cast<std::uint32_t>(static_cast<std::uint32_t>(moves.edge_perm[m][edge]) *
                                                     kSlicePermCount) +
                          moves.slice_perm[m][slice]);
                 }
             });
}

// ---------------------------------------------------------------------------
// Binary cache layout: a fixed header followed by the raw table payload.
// ---------------------------------------------------------------------------

constexpr char kCacheMagic[8] = {'A', 'B', 'Y', 'S', 'T', 'B', 'L', 'S'};

void write_raw(std::ofstream& stream, const void* data, std::size_t bytes) {
    stream.write(static_cast<const char*>(data), static_cast<std::streamsize>(bytes));
}

void read_raw(std::ifstream& stream, void* data, std::size_t bytes) {
    stream.read(static_cast<char*>(data), static_cast<std::streamsize>(bytes));
}

template <typename T, std::size_t N>
void write_array(std::ofstream& stream, const std::array<T, N>& array) {
    write_raw(stream, array.data(), sizeof(T) * N);
}

template <typename T, std::size_t Outer, std::size_t Inner>
void write_matrix(std::ofstream& stream, const std::array<std::array<T, Inner>, Outer>& matrix) {
    for (const auto& row : matrix) {
        write_array(stream, row);
    }
}

template <typename T, std::size_t Outer, std::size_t Inner>
void read_matrix(std::ifstream& stream, std::array<std::array<T, Inner>, Outer>& matrix) {
    for (auto& row : matrix) {
        read_raw(stream, row.data(), sizeof(T) * Inner);
    }
}

}  // namespace

std::uint64_t Tables::memory_bytes() const noexcept {
    return static_cast<std::uint64_t>(sizeof(MoveTables)) + pruning.twist_flip.size() + pruning.twist_slice.size() +
           pruning.corner_slice.size() + pruning.edge_slice.size();
}

void build_move_tables(MoveTables& tables) {
    for (std::size_t m = 0; m < core::kMoveCount; ++m) {
        const auto move = static_cast<core::Move>(m);
        for (std::uint16_t value = 0; value < kTwistCount; ++value) {
            core::CubieCube cube = core::CubieCube::solved();
            set_twist(cube, value);
            cube.apply(move);
            tables.twist[m][value] = get_twist(cube);
        }
        for (std::uint16_t value = 0; value < kFlipCount; ++value) {
            core::CubieCube cube = core::CubieCube::solved();
            set_flip(cube, value);
            cube.apply(move);
            tables.flip[m][value] = get_flip(cube);
        }
        for (std::uint16_t value = 0; value < kSliceCount; ++value) {
            core::CubieCube cube = core::CubieCube::solved();
            set_slice(cube, value);
            cube.apply(move);
            tables.slice[m][value] = get_slice(cube);
        }
    }
    for (std::size_t step = 0; step < kPhase2Moves.size(); ++step) {
        const core::Move move = kPhase2Moves[step];
        for (std::uint32_t rank = 0; rank < kCornerPermCount; ++rank) {
            core::CubieCube cube = core::CubieCube::solved();
            set_corner_perm(cube, static_cast<std::uint16_t>(rank));
            cube.apply(move);
            tables.corner_perm[step][rank] = get_corner_perm(cube);
        }
        for (std::uint32_t rank = 0; rank < kEdgePermCount; ++rank) {
            core::CubieCube cube = core::CubieCube::solved();
            set_edge_perm(cube, static_cast<std::uint16_t>(rank));
            cube.apply(move);
            tables.edge_perm[step][rank] = get_edge_perm(cube);
        }
        for (std::uint8_t rank = 0; rank < kSlicePermCount; ++rank) {
            core::CubieCube cube = core::CubieCube::solved();
            set_slice_perm(cube, rank);
            cube.apply(move);
            tables.slice_perm[step][rank] = get_slice_perm(cube);
        }
    }
}

bool MoveTables::validate() const {
    core::Random rng(0x5EED1234);
    for (int trial = 0; trial < 64; ++trial) {
        const core::CubieCube state = core::random_state(rng);
        for (std::size_t m = 0; m < core::kMoveCount; ++m) {
            const auto move = static_cast<core::Move>(m);
            const core::CubieCube next = state.applied(move);
            if (this->twist[m][get_twist(state)] != get_twist(next))
                return false;
            if (this->flip[m][get_flip(state)] != get_flip(next))
                return false;
            if (this->slice[m][get_slice(state)] != get_slice(next))
                return false;
        }
    }
    for (int trial = 0; trial < 64; ++trial) {
        core::CubieCube state = core::CubieCube::solved();
        set_corner_perm(state, static_cast<std::uint16_t>(rng.uniform(kCornerPermCount)));
        set_edge_perm(state, static_cast<std::uint16_t>(rng.uniform(kEdgePermCount)));
        set_slice_perm(state, static_cast<std::uint8_t>(rng.uniform(kSlicePermCount)));
        for (std::size_t step = 0; step < kPhase2Moves.size(); ++step) {
            const core::CubieCube next = state.applied(kPhase2Moves[step]);
            if (this->corner_perm[step][get_corner_perm(state)] != get_corner_perm(next))
                return false;
            if (this->edge_perm[step][get_edge_perm(state)] != get_edge_perm(next))
                return false;
            if (this->slice_perm[step][get_slice_perm(state)] != get_slice_perm(next))
                return false;
        }
    }
    return true;
}

namespace {

void log_timing(const char* label, double seconds) {
    // Off by default: table construction is an implementation detail. Configure
    // with -DABYSS_TABLE_TIMINGS=ON to see where the time goes on a first run.
#ifdef ABYSS_TABLE_TIMINGS
    std::fprintf(stderr, "[abyss] %s built in %.3f s\n", label, seconds);
#else
    (void)label;
    (void)seconds;
#endif
}

}  // namespace

void build_tables(Tables& tables) {
    Stopwatch stopwatch;
    build_move_tables(tables.moves);
    log_timing("move tables", stopwatch.seconds());
    build_pruning_twist_flip(tables.pruning, tables.moves);
    log_timing("twist_flip", stopwatch.seconds());
    build_pruning_twist_slice(tables.pruning, tables.moves);
    log_timing("twist_slice", stopwatch.seconds());
    build_pruning_corner_slice(tables.pruning, tables.moves);
    log_timing("corner_slice", stopwatch.seconds());
    build_pruning_edge_slice(tables.pruning, tables.moves);
    log_timing("edge_slice", stopwatch.seconds());
    tables.build_seconds = stopwatch.seconds();
}

namespace {

bool load_from_file(const std::filesystem::path& path, Tables& tables) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        return false;
    }
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return false;
    }
    char magic[8]{};
    std::uint32_t version = 0;
    std::uint64_t twist_flip = 0;
    std::uint64_t twist_slice = 0;
    std::uint64_t corner_slice = 0;
    std::uint64_t edge_slice = 0;
    read_raw(stream, magic, sizeof(magic));
    read_raw(stream, &version, sizeof(version));
    read_raw(stream, &twist_flip, sizeof(twist_flip));
    read_raw(stream, &twist_slice, sizeof(twist_slice));
    read_raw(stream, &corner_slice, sizeof(corner_slice));
    read_raw(stream, &edge_slice, sizeof(edge_slice));
    if (std::memcmp(magic, kCacheMagic, sizeof(magic)) != 0 || version != TableRepository::kCacheVersion ||
        twist_flip != kTwistCount * kFlipCount || twist_slice != kTwistCount * kSliceCount ||
        corner_slice != kCornerPermCount * kSlicePermCount || edge_slice != kEdgePermCount * kSlicePermCount) {
        return false;
    }
    read_matrix(stream, tables.moves.twist);
    read_matrix(stream, tables.moves.flip);
    read_matrix(stream, tables.moves.slice);
    read_matrix(stream, tables.moves.corner_perm);
    read_matrix(stream, tables.moves.edge_perm);
    read_matrix(stream, tables.moves.slice_perm);

    tables.pruning.twist_flip.resize(static_cast<std::size_t>(twist_flip));
    tables.pruning.twist_slice.resize(static_cast<std::size_t>(twist_slice));
    tables.pruning.corner_slice.resize(static_cast<std::size_t>(corner_slice));
    tables.pruning.edge_slice.resize(static_cast<std::size_t>(edge_slice));
    read_raw(stream, tables.pruning.twist_flip.data(), tables.pruning.twist_flip.size());
    read_raw(stream, tables.pruning.twist_slice.data(), tables.pruning.twist_slice.size());
    read_raw(stream, tables.pruning.corner_slice.data(), tables.pruning.corner_slice.size());
    read_raw(stream, tables.pruning.edge_slice.data(), tables.pruning.edge_slice.size());
    return static_cast<bool>(stream);
}

bool save_to_file(const std::filesystem::path& path, const Tables& tables) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    stream.write(kCacheMagic, sizeof(kCacheMagic));
    const std::uint32_t version = TableRepository::kCacheVersion;
    write_raw(stream, &version, sizeof(version));
    const std::uint64_t twist_flip = tables.pruning.twist_flip.size();
    const std::uint64_t twist_slice = tables.pruning.twist_slice.size();
    const std::uint64_t corner_slice = tables.pruning.corner_slice.size();
    const std::uint64_t edge_slice = tables.pruning.edge_slice.size();
    write_raw(stream, &twist_flip, sizeof(twist_flip));
    write_raw(stream, &twist_slice, sizeof(twist_slice));
    write_raw(stream, &corner_slice, sizeof(corner_slice));
    write_raw(stream, &edge_slice, sizeof(edge_slice));
    write_matrix(stream, tables.moves.twist);
    write_matrix(stream, tables.moves.flip);
    write_matrix(stream, tables.moves.slice);
    write_matrix(stream, tables.moves.corner_perm);
    write_matrix(stream, tables.moves.edge_perm);
    write_matrix(stream, tables.moves.slice_perm);
    write_raw(stream, tables.pruning.twist_flip.data(), tables.pruning.twist_flip.size());
    write_raw(stream, tables.pruning.twist_slice.data(), tables.pruning.twist_slice.size());
    write_raw(stream, tables.pruning.corner_slice.data(), tables.pruning.corner_slice.size());
    write_raw(stream, tables.pruning.edge_slice.data(), tables.pruning.edge_slice.size());
    stream.flush();
    return static_cast<bool>(stream);
}

}  // namespace

std::shared_ptr<const Tables> TableRepository::get(const std::string& cache_dir) {
    static std::mutex mutex;
    static std::shared_ptr<const Tables> cached;
    std::lock_guard<std::mutex> lock(mutex);
    if (cached) {
        return cached;
    }
    auto tables = std::make_shared<Tables>();
    if (!cache_dir.empty()) {
        const auto path = std::filesystem::path(cache_dir) / "abyss-two-phase-tables.bin";
        if (load_from_file(path, *tables)) {
            tables->loaded_from_cache = true;
            cached = tables;
            return cached;
        }
    }
    build_tables(*tables);
    if (!cache_dir.empty()) {
        const auto path = std::filesystem::path(cache_dir) / "abyss-two-phase-tables.bin";
        (void)save_to_file(path, *tables);
    }
    cached = tables;
    return cached;
}

}  // namespace abyss::algorithms::kociemba

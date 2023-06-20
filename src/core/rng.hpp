// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

namespace mr {

// Deterministic xoshiro256** seeded through splitmix64. A given seed
// always replays the identical sequence on every platform.
class Rng {
public:
    explicit Rng(std::uint64_t seed = 0);

    std::uint64_t next();
    std::uint64_t below(std::uint64_t bound); // [0, bound)
    int range(int lo, int hi);                // inclusive
    double uniform();                         // [0, 1)
    bool chance(double probability);          // [0, 1]

    template <typename T>
    const T& pick(const std::vector<T>& items) {
        return items[static_cast<std::size_t>(below(items.size()))];
    }

private:
    std::uint64_t state_[4]{};
};

std::uint64_t hashCombine(std::uint64_t a, std::uint64_t b);

} // namespace mr

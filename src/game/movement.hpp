// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

#include "core/types.hpp"

namespace mr {

// Smooth grid movement: an actor has a continuous position, turns are
// decided (via onCenter) whenever it reaches a cell centre, and movement
// stops cleanly at cell centres facing a wall. `canEnter(cell)` decides
// passability for the raw (possibly out-of-bounds wrap) target cell, and
// `onCenter(cell)` may teleport the actor (portals / wrap tunnels).
struct Mover {
    Vec2d pos{1.0, 1.0};
    Dir dir = Dir::None;
    Dir desired = Dir::None;

    [[nodiscard]] Vec2i cell() const {
        return {static_cast<int>(std::lround(pos.x)), static_cast<int>(std::lround(pos.y))};
    }
    [[nodiscard]] bool atCentre() const {
        return std::abs(pos.x - std::round(pos.x)) < 1e-9 &&
               std::abs(pos.y - std::round(pos.y)) < 1e-9;
    }

    void snapTo(Vec2i c) { pos = {static_cast<double>(c.x), static_cast<double>(c.y)}; }

    template <typename CanEnter, typename OnCentre>
    void step(double distance, CanEnter&& canEnter, OnCentre&& onCenter) {
        double remaining = std::max(0.0, distance);
        int guard = 0;
        while (remaining > 1e-9 && guard++ < 16) {
            if (atCentre()) {
                Vec2i c = cell();
                onCenter(c);
                if (dir == Dir::None) return;
                if (!atCentre()) continue; // teleported by onCenter
                Vec2i centreNow = cell();
                Vec2i ahead{centreNow.x + dirDelta(dir).x, centreNow.y + dirDelta(dir).y};
                if (!canEnter(ahead)) return;
                double move = std::min(remaining, 1.0);
                pos.x += static_cast<double>(dirDelta(dir).x) * move;
                pos.y += static_cast<double>(dirDelta(dir).y) * move;
                remaining -= move;
                if (move >= 1.0 - 1e-9) pos = {std::round(pos.x), std::round(pos.y)};
            } else {
                if (dir == Dir::None) return;
                // Next centre along the movement axis.
                double targetX = pos.x;
                double targetY = pos.y;
                if (dir == Dir::Right) targetX = std::floor(pos.x) + 1.0;
                if (dir == Dir::Left) targetX = std::ceil(pos.x) - 1.0;
                if (dir == Dir::Down) targetY = std::floor(pos.y) + 1.0;
                if (dir == Dir::Up) targetY = std::ceil(pos.y) - 1.0;
                double room = std::abs((targetX - pos.x) + (targetY - pos.y));
                if (room < 1e-9) {
                    pos = {std::round(pos.x), std::round(pos.y)};
                    continue;
                }
                double move = std::min(remaining, room);
                pos.x += static_cast<double>(dirDelta(dir).x) * move;
                pos.y += static_cast<double>(dirDelta(dir).y) * move;
                remaining -= move;
                if (move >= room - 1e-9) {
                    pos.x = targetX;
                    pos.y = targetY;
                }
            }
        }
    }
};

} // namespace mr

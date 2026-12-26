// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/types.hpp"
#include "platform/terminal.hpp"

namespace mr {

struct CellStyle {
    int fg = -1; // xterm-256 palette index, -1 = terminal default
    int bg = -1;
    bool bold = false;
    bool dim = false;
    bool underline = false;
    bool operator==(const CellStyle&) const = default;
};

struct FrameCell {
    std::string glyph = " ";
    CellStyle style;
    bool operator==(const FrameCell&) const = default;
};

struct Theme {
    int wall = 208;
    int wallAlt = 166;
    int floor = 240;
    int player = 255;
    int shard = 228;
    int flare = 220;
    int treasure = 220;
    int danger = 196;
    int frightened = 27;
    int returning = 245;
    int accent = 208;
    int text = 252;
    int dim = 244;
    int panel = 238;
    int bg = 233;
    int panelBg = 236;
    int hudBg = 234;
    int portal = 141;
    int trap = 196;
    int slime = 78;
    int barrier = 166;
    int enemyHunter = 196;
    int enemyAmbusher = 201;
    int enemyStalker = 141;
    int enemyWarden = 214;
    int enemyPhantom = 105;
    int enemyMimic = 220;
    int enemyCrawler = 82;
    int enemyTwin = 171;
    int enemyBoss = 160;
    int itemShield = 39;
    int itemSpeed = 46;
    int itemFreeze = 45;
    int itemMagnet = 207;
    int itemMap = 81;
    int itemLife = 197;
};

Theme themeFor(ThemeKind kind, bool useColor);

class FrameBuffer {
public:
    FrameBuffer(int width, int height);
    void resize(int width, int height);
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] const std::vector<FrameCell>& cells() const { return cells_; }
    void clear(CellStyle style = {});
    void set(int x, int y, std::string_view glyph, CellStyle style);
    void set(int x, int y, char glyph, CellStyle style);
    void text(int x, int y, std::string_view str, CellStyle style);
    void centeredText(int y, std::string_view str, CellStyle style);
    void box(int x, int y, int w, int h, const Theme& theme, bool unicode);
    void fillRect(int x, int y, int w, int h, CellStyle style);

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<FrameCell> cells_;
};

// Double-buffered diff renderer: only changed cells are emitted, grouped
// into runs sharing a style, so frames never flicker.
class Renderer {
public:
    explicit Renderer(Terminal& terminal) : term_(terminal) {}
    void render(const FrameBuffer& frame);
    void invalidate() { prev_.clear(); prevWidth_ = -1; }
    void bell() { term_.bell(); }

private:
    Terminal& term_;
    std::vector<FrameCell> prev_;
    int prevWidth_ = -1;
    int prevHeight_ = -1;
    bool first_ = true;
};

std::string wallGlyph(bool up, bool down, bool left, bool right, WallStyle style, bool unicode);

} // namespace mr

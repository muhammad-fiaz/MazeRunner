// SPDX-License-Identifier: GPL-3.0-only
#include "renderer.hpp"

#include <algorithm>

namespace mr {

Theme themeFor(ThemeKind kind, bool useColor) {
    Theme t;
    if (!useColor || kind == ThemeKind::Mono) {
        t.wall = 7;
        t.wallAlt = 7;
        t.floor = 8;
        t.player = 15;
        t.shard = 7;
        t.flare = 15;
        t.treasure = 15;
        t.danger = 7;
        t.frightened = 8;
        t.returning = 8;
        t.accent = 15;
        t.text = 7;
        t.dim = 8;
        t.panel = 8;
        t.bg = -1;
        t.panelBg = -1;
        t.hudBg = -1;
        t.portal = 7;
        t.trap = 7;
        t.slime = 8;
        t.barrier = 7;
        t.enemyHunter = 15;
        t.enemyAmbusher = 15;
        t.enemyStalker = 8;
        t.enemyWarden = 15;
        t.enemyPhantom = 8;
        t.enemyMimic = 15;
        t.enemyCrawler = 7;
        t.enemyTwin = 15;
        t.enemyBoss = 15;
        t.itemShield = 7;
        t.itemSpeed = 7;
        t.itemFreeze = 7;
        t.itemMagnet = 7;
        t.itemMap = 7;
        t.itemLife = 15;
        return t;
    }
    if (kind == ThemeKind::Spectre) {
        t.wall = 69;
        t.wallAlt = 63;
        t.floor = 245;
        t.player = 231;
        t.shard = 123;
        t.flare = 159;
        t.treasure = 220;
        t.danger = 197;
        t.frightened = 51;
        t.returning = 245;
        t.accent = 141;
        t.text = 231;
        t.dim = 250;
        t.panel = 141;
        t.bg = 16;
        t.panelBg = 233;
        t.hudBg = 232;
        t.portal = 201;
        t.trap = 197;
        t.slime = 120;
        t.barrier = 135;
        t.enemyHunter = 197;
        t.enemyAmbusher = 213;
        t.enemyStalker = 147;
        t.enemyWarden = 214;
        t.enemyPhantom = 207;
        t.enemyMimic = 220;
        t.enemyCrawler = 118;
        t.enemyTwin = 177;
        t.enemyBoss = 160;
        t.itemShield = 51;
        t.itemSpeed = 84;
        t.itemFreeze = 123;
        t.itemMagnet = 213;
        t.itemMap = 117;
        t.itemLife = 203;
        return t;
    }
    // Ember (default): warm retro arcade palette on black.
    t.wall = 208;
    t.wallAlt = 166;
    t.floor = 245;
    t.player = 231;
    t.shard = 229;
    t.flare = 220;
    t.treasure = 220;
    t.danger = 196;
    t.frightened = 45;
    t.returning = 245;
    t.accent = 214;
    t.text = 231;
    t.dim = 250;
    t.panel = 214;
    t.bg = 16;
    t.panelBg = 233;
    t.hudBg = 232;
    t.portal = 141;
    t.trap = 196;
    t.slime = 118;
    t.barrier = 208;
    t.enemyHunter = 196;
    t.enemyAmbusher = 201;
    t.enemyStalker = 141;
    t.enemyWarden = 214;
    t.enemyPhantom = 111;
    t.enemyMimic = 220;
    t.enemyCrawler = 118;
    t.enemyTwin = 177;
    t.enemyBoss = 160;
    t.itemShield = 51;
    t.itemSpeed = 118;
    t.itemFreeze = 87;
    t.itemMagnet = 213;
    t.itemMap = 117;
    t.itemLife = 203;
    return t;
}

FrameBuffer::FrameBuffer(int width, int height) { resize(width, height); }

void FrameBuffer::resize(int width, int height) {
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    cells_.assign(static_cast<std::size_t>(width_ * height_), FrameCell{});
}

void FrameBuffer::clear(CellStyle style) {
    for (auto& c : cells_) {
        c.glyph = " ";
        c.style = style;
    }
}

void FrameBuffer::set(int x, int y, std::string_view glyph, CellStyle style) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    FrameCell& cell = cells_[static_cast<std::size_t>(y * width_ + x)];
    cell.glyph = std::string(glyph);
    cell.style = style;
}

void FrameBuffer::set(int x, int y, char glyph, CellStyle style) {
    set(x, y, std::string_view(&glyph, 1), style);
}

void FrameBuffer::text(int x, int y, std::string_view str, CellStyle style) {
    int cx = x;
    // Byte-wise: glyphs we draw are single-width; UTF-8 multibyte sequences
    // are written through as part of the run but occupy one terminal cell.
    // Callers pass pre-measured strings; we advance by code point for text
    // drawing of mostly-ASCII content, tracking columns by bytes for ASCII.
    for (std::size_t i = 0; i < str.size();) {
        unsigned char c = static_cast<unsigned char>(str[i]);
        std::size_t len = 1;
        if (c >= 0xf0) len = 4;
        else if (c >= 0xe0) len = 3;
        else if (c >= 0xc0) len = 2;
        if (i + len > str.size()) len = str.size() - i;
        set(cx, y, str.substr(i, len), style);
        i += len;
        ++cx;
    }
}

void FrameBuffer::centeredText(int y, std::string_view str, CellStyle style) {
    // Approximate display width by code points.
    int width = 0;
    for (std::size_t i = 0; i < str.size();) {
        unsigned char c = static_cast<unsigned char>(str[i]);
        if (c >= 0xf0) i += 4;
        else if (c >= 0xe0) i += 3;
        else if (c >= 0xc0) i += 2;
        else i += 1;
        ++width;
    }
    text((width_ - width) / 2, y, str, style);
}

void FrameBuffer::box(int x, int y, int w, int h, const Theme& theme, bool unicode) {
    if (w < 2 || h < 2) return;
    CellStyle style{theme.accent, theme.panelBg};
    std::string tl = unicode ? "┌" : "+";
    std::string tr = unicode ? "┐" : "+";
    std::string bl = unicode ? "└" : "+";
    std::string br = unicode ? "┘" : "+";
    std::string hz = unicode ? "─" : "-";
    std::string vt = unicode ? "│" : "|";
    set(x, y, tl, style);
    set(x + w - 1, y, tr, style);
    set(x, y + h - 1, bl, style);
    set(x + w - 1, y + h - 1, br, style);
    for (int cx = x + 1; cx < x + w - 1; ++cx) {
        set(cx, y, hz, style);
        set(cx, y + h - 1, hz, style);
    }
    for (int cy = y + 1; cy < y + h - 1; ++cy) {
        set(x, cy, vt, style);
        set(x + w - 1, cy, vt, style);
    }
}

void FrameBuffer::fillRect(int x, int y, int w, int h, CellStyle style) {
    for (int cy = y; cy < y + h; ++cy) {
        for (int cx = x; cx < x + w; ++cx) set(cx, cy, " ", style);
    }
}

std::string wallGlyph(bool up, bool down, bool left, bool right, WallStyle style, bool unicode) {
    if (style == WallStyle::Classic) return "#";
    if (style == WallStyle::Hatch) return unicode ? "▓" : "#";
    if (style == WallStyle::Box) {
        if (!unicode) return "#";
        int mask = (up ? 1 : 0) | (down ? 2 : 0) | (left ? 4 : 0) | (right ? 8 : 0);
        // Box-drawing chars keyed by connection mask (up/down/left/right).
        switch (mask) {
            case 0: return "•";
            case 1: return "╵";
            case 2: return "╷";
            case 3: return "│";
            case 4: return "╴";
            case 5: return "┘";
            case 6: return "┐";
            case 7: return "┤";
            case 8: return "╶";
            case 9: return "└";
            case 10: return "┌";
            case 11: return "├";
            case 12: return "─";
            case 13: return "┴";
            case 14: return "┬";
            case 15: return "┼";
        }
        return "#";
    }
    return unicode ? "█" : "#";
}

namespace {
std::string styleSequence(const CellStyle& style) {
    std::string out = "\033[0m";
    if (style.bold) out += "\033[1m";
    if (style.dim) out += "\033[2m";
    if (style.underline) out += "\033[4m";
    if (style.fg >= 0) out += "\033[38;5;" + std::to_string(style.fg) + "m";
    if (style.bg >= 0) out += "\033[48;5;" + std::to_string(style.bg) + "m";
    return out;
}
} // namespace

void Renderer::render(const FrameBuffer& frame) {
    const int w = frame.width();
    const int h = frame.height();
    bool sizeChanged = (w != prevWidth_ || h != prevHeight_);
    std::string out;
    if (first_ || sizeChanged) {
        out += "\033[2J";
        prev_.assign(static_cast<std::size_t>(w * h), FrameCell{});
        // Force a sentinel so every cell differs on the first frame.
        for (auto& c : prev_) c.glyph = "\x01";
    }
    out.reserve(static_cast<std::size_t>(w * h * 4));
    CellStyle currentStyle{-2, -2};
    bool cursorKnown = false;
    for (int y = 0; y < h; ++y) {
        int x = 0;
        while (x < w) {
            std::size_t idx = static_cast<std::size_t>(y * w + x);
            const FrameCell& cell = frame.cells()[idx];
            const FrameCell& prev = prev_[idx];
            if (cell == prev) {
                ++x;
                continue;
            }
            // Start a run at (x, y).
            out += "\033[" + std::to_string(y + 1) + ";" + std::to_string(x + 1) + "H";
            cursorKnown = true;
            (void)cursorKnown;
            while (x < w) {
                std::size_t i2 = static_cast<std::size_t>(y * w + x);
                const FrameCell& c2 = frame.cells()[i2];
                if (c2 == prev_[i2]) break;
                if (!(c2.style == currentStyle)) {
                    out += styleSequence(c2.style);
                    currentStyle = c2.style;
                }
                out += c2.glyph;
                ++x;
            }
        }
    }
    out += "\033[0m";
    term_.write(out);
    prev_ = frame.cells();
    prevWidth_ = w;
    prevHeight_ = h;
    first_ = false;
}

} // namespace mr

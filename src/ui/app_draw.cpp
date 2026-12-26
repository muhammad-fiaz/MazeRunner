// SPDX-License-Identifier: GPL-3.0-only
#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "mazerunner/version.hpp"

namespace mr {
namespace {

int displayWidth(std::string_view s) {
    int w = 0;
    for (std::size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0xf0) i += 4;
        else if (c >= 0xe0) i += 3;
        else if (c >= 0xc0) i += 2;
        else i += 1;
        ++w;
    }
    return w;
}

void drawWrapped(FrameBuffer& frame, int x, int y, int width, const std::string& text,
                 CellStyle style, int& outY) {
    std::istringstream words(text);
    std::string word;
    int cx = x;
    int cy = y;
    bool lineStart = true;
    while (words >> word) {
        int ww = displayWidth(word);
        if (!lineStart && cx + 1 + ww > x + width) {
            ++cy;
            cx = x;
            lineStart = true;
        }
        if (!lineStart) {
            cx += 1;
        }
        frame.text(cx, cy, word, style);
        cx += ww;
        lineStart = false;
    }
    outY = cy + 1;
}

std::string barText(double fraction, int cells, bool unicode) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    int filled = static_cast<int>(std::round(fraction * cells));
    std::string out;
    for (int i = 0; i < cells; ++i) {
        if (i < filled) out += unicode ? "█" : "#";
        else out += unicode ? "░" : "-";
    }
    return out;
}

int enemyColor(const Enemy& e, const Theme& theme) {
    if (e.state == EnemyState::Frightened) {
        if (e.frightenedTimer < 2.0 && static_cast<int>(e.frightenedTimer * 6) % 2 == 0) {
            return theme.text;
        }
        return theme.frightened;
    }
    if (e.state == EnemyState::Returning) return theme.returning;
    if (e.state == EnemyState::Stunned) return theme.danger;
    switch (e.kind) {
        case EnemyKind::Hunter: return theme.enemyHunter;
        case EnemyKind::Ambusher: return theme.enemyAmbusher;
        case EnemyKind::Stalker: return theme.enemyStalker;
        case EnemyKind::Warden: return theme.enemyWarden;
        case EnemyKind::Phantom: return theme.enemyPhantom;
        case EnemyKind::Mimic: return theme.enemyMimic;
        case EnemyKind::Crawler: return theme.enemyCrawler;
        case EnemyKind::Twin: return theme.enemyTwin;
        case EnemyKind::Boss: return theme.enemyBoss;
    }
    return theme.danger;
}

std::string secondsText(double s) {
    long total = static_cast<long>(s);
    long m = total / 60;
    long sec = total % 60;
    return std::to_string(m) + ":" + (sec < 10 ? "0" : "") + std::to_string(sec);
}

} // namespace

void App::renderFrame() {
    auto [w, h] = term_.size();
    if (w <= 0 || h <= 0) return;
    const Theme theme = themeFor(settings_.theme, settings_.color && !forceNoColor_);
    FrameBuffer frame(w, h);
    frame.clear({theme.text, theme.bg});

    if (w < 60 || h < 20) {
        frame.centeredText(h / 2 - 1, "MAZERUNNER", {theme.accent, theme.bg});
        frame.centeredText(h / 2, "Terminal too small.", {theme.text, theme.bg});
        frame.centeredText(h / 2 + 1, "Resize to at least 60x20 (now " + std::to_string(w) + "x" +
                                          std::to_string(h) + ").",
                           {theme.dim, theme.bg});
        frame.centeredText(h / 2 + 2, "The game is paused while the window is too small.",
                           {theme.dim, theme.bg});
        renderer_.render(frame);
        return;
    }

    switch (screen_) {
        case Screen::Main: drawMainMenu(frame, w, h, theme); break;
        case Screen::Playing: drawGame(frame, w, h, theme); break;
        case Screen::Paused: drawGame(frame, w, h, theme); drawPaused(frame, w, h, theme); break;
        case Screen::LevelComplete:
            drawGame(frame, w, h, theme);
            drawLevelComplete(frame, w, h, theme);
            break;
        case Screen::Upgrade: drawUpgrade(frame, w, h, theme); break;
        case Screen::GameOver: drawGameOver(frame, w, h, theme); break;
        case Screen::Settings: drawSettings(frame, w, h, theme); break;
        case Screen::HighScores: drawHighScores(frame, w, h, theme); break;
        case Screen::Achievements: drawAchievements(frame, w, h, theme); break;
        case Screen::Bestiary: drawBestiary(frame, w, h, theme); break;
        case Screen::HowToPlay: drawHowToPlay(frame, w, h, theme); break;
        case Screen::About: drawAbout(frame, w, h, theme); break;
        case Screen::TextEntry: drawTextEntry(frame, w, h, theme); break;
        case Screen::Note: drawGame(frame, w, h, theme); drawNote(frame, w, h, theme); break;
        case Screen::Confirm:
            if (game_ && (screen_ == Screen::Confirm)) {
                // Keep the last game visible behind confirmations when fitted.
                drawGame(frame, w, h, theme);
            }
            drawConfirm(frame, w, h, theme);
            break;
    }

    if (toastTimer_ > 0.0 && !toastText_.empty()) {
        CellStyle style{theme.player, theme.panel};
        int tw = displayWidth(toastText_) + 4;
        int x = std::max(0, (w - tw) / 2);
        int y = std::max(0, h - 3);
        frame.fillRect(x, y, std::min(tw, w - x), 1, style);
        frame.text(x + 2, y, toastText_, style);
    }
    renderer_.render(frame);
}

void App::drawGame(FrameBuffer& frame, int w, int h, const Theme& theme) {
    if (!game_) {
        frame.centeredText(h / 2, "No run in progress.", {theme.text, theme.bg});
        return;
    }
    const Maze& maze = game_->maze();
    const PlayerState& player = game_->player();
    const bool wide = w >= 110 && h >= 32;
    const bool compact = w < 90 || h < 28;

    const int panelW = 28;
    const int panelGap = 2;
    int mazeW = wide ? (w - panelW - panelGap - 2) : (w - 2);
    int mazeH = h - (wide ? 4 : (compact ? 5 : 6));
    if (mazeW < 10) mazeW = 10;
    if (mazeH < 5) mazeH = 5;
    int viewW = std::min(mazeW, maze.width);
    int viewH = std::min(mazeH, maze.height);

    int totalW = wide ? (viewW + panelGap + panelW) : viewW;
    int originX = std::max(0, (w - totalW) / 2);
    int totalH = viewH + (wide ? 2 : (compact ? 4 : 5));
    int originY = std::max(1, (h - totalH) / 2);

    // Title line (centered over the playfield).
    {
        std::string title = "MAZERUNNER";
        std::string info = "Level " + std::to_string(game_->level()) + "   Score " +
                           std::to_string(game_->score()) + "   Shards left " +
                           std::to_string(game_->shardsRemaining());
        std::string line = title + "  " + info;
        int titleX = std::max(0, (w - displayWidth(line)) / 2);
        frame.text(titleX, std::max(0, originY - 1), title, {theme.accent, theme.bg, true, false, true});
        frame.text(titleX + displayWidth(title) + 2, std::max(0, originY - 1), info, {theme.text, theme.bg});
        std::string ev = levelEventName(game_->event());
        if (game_->event() != LevelEvent::None) {
            frame.text(std::max(0, w - displayWidth(ev) - 1), std::max(0, originY - 1), ev,
                       {theme.danger, theme.bg});
        }
    }

    int mazeX = originX;
    int mazeY = originY;
    int camX = 0;
    int camY = 0;
    if (maze.width > viewW) {
        camX = std::clamp(player.cell().x - viewW / 2, 0, maze.width - viewW);
    }
    if (maze.height > viewH) {
        camY = std::clamp(player.cell().y - viewH / 2, 0, maze.height - viewH);
    }

    bool blackout = game_->event() == LevelEvent::Blackout;
    bool mapReveal = game_->mapRevealActive();
    int light = game_->lightRadius();
    const BlockedSet& lockdown = game_->lockdownWalls();

    auto isDark = [&](Vec2i world) {
        if (!blackout || mapReveal) return false;
        return manhattan(world, player.cell()) > light;
    };

    // Tiles.
    for (int vy = 0; vy < viewH; ++vy) {
        for (int vx = 0; vx < viewW; ++vx) {
            Vec2i cell{camX + vx, camY + vy};
            int sx = mazeX + vx;
            int sy = mazeY + vy;
            Tile tile = maze.at(cell);
            bool dark = isDark(cell);
            if (tile == Tile::Wall) {
                bool up = !maze.traversable({cell.x, cell.y - 1});
                bool down = !maze.traversable({cell.x, cell.y + 1});
                bool left = !maze.traversable({cell.x - 1, cell.y});
                bool right = !maze.traversable({cell.x + 1, cell.y});
                std::string glyph = wallGlyph(up, down, left, right, settings_.wallStyle,
                                              settings_.unicode);
                int fg = dark ? theme.floor : theme.wall;
                frame.set(sx, sy, glyph, {fg, theme.bg});
                continue;
            }
            std::string glyph = " ";
            int fg = dark ? theme.floor : theme.floor;
            if (tile == Tile::Portal) {
                glyph = settings_.unicode ? "◉" : "O";
                fg = dark ? theme.floor : theme.portal;
            } else if (tile == Tile::Trap) {
                glyph = settings_.unicode ? "▲" : "^";
                fg = dark ? theme.floor : theme.trap;
            } else if (tile == Tile::Den) {
                glyph = ":";
                fg = dark ? theme.floor : theme.dim;
            }
            // Shards / notes show through darkness only with map reveal.
            if (game_->hasShard(cell) && !dark) glyph = ".", fg = theme.shard;
            if (game_->mapRevealActive() && game_->hasShard(cell)) glyph = ".", fg = theme.shard;
            frame.set(sx, sy, glyph, {fg, theme.bg});
        }
    }

    auto screenPos = [&](Vec2i cell, int& sx, int& sy) {
        sx = mazeX + (cell.x - camX);
        sy = mazeY + (cell.y - camY);
        return cell.x >= camX && cell.x < camX + viewW && cell.y >= camY &&
               cell.y < camY + viewH;
    };

    // Slime.
    for (const auto& [cell, _t] : game_->slime()) {
        int sx = 0;
        int sy = 0;
        if (screenPos(cell, sx, sy) && !isDark(cell)) frame.set(sx, sy, "~", {theme.slime, theme.bg});
    }
    // Story notes.
    for (Vec2i cell : game_->notesRemaining()) {
        int sx = 0;
        int sy = 0;
        if (screenPos(cell, sx, sy) && !isDark(cell)) {
            frame.set(sx, sy, "?", {theme.accent, theme.bg});
        }
    }
    // Flares and items.
    for (int vy = 0; vy < viewH; ++vy) {
        for (int vx = 0; vx < viewW; ++vx) {
            Vec2i cell{camX + vx, camY + vy};
            if (isDark(cell) && !mapReveal) continue;
            int sx = mazeX + vx;
            int sy = mazeY + vy;
            if (game_->hasFlare(cell)) {
                frame.set(sx, sy, "*", {theme.flare, theme.bg});
                continue;
            }
            auto itemIt = game_->items().find(cell);
            if (itemIt != game_->items().end()) {
                char glyph = '?';
                int fg = theme.accent;
                switch (itemIt->second) {
                    case ItemKind::Shield: glyph = 'D'; fg = theme.itemShield; break;
                    case ItemKind::Speed: glyph = '>'; fg = theme.itemSpeed; break;
                    case ItemKind::Freeze: glyph = 'I'; fg = theme.itemFreeze; break;
                    case ItemKind::Magnet: glyph = 'G'; fg = theme.itemMagnet; break;
                    case ItemKind::MapReveal: glyph = 'R'; fg = theme.itemMap; break;
                    case ItemKind::ExtraLife: glyph = 'L'; fg = theme.itemLife; break;
                }
                frame.set(sx, sy, std::string(1, glyph), {fg, theme.bg});
            }
        }
    }
    // Treasure.
    if (game_->treasureActive()) {
        int sx = 0;
        int sy = 0;
        Vec2i tp = game_->treasurePos();
        if (screenPos(tp, sx, sy) && (!isDark(tp) || mapReveal)) {
            bool blink = static_cast<int>(elapsed_ * 3) % 2 == 0;
            frame.set(sx, sy, "$", {blink ? theme.treasure : theme.text, theme.bg});
        }
    }
    // Temporary walls and lockdown doors.
    for (const auto& [cell, _t] : game_->barriers()) {
        int sx = 0;
        int sy = 0;
        if (screenPos(cell, sx, sy)) frame.set(sx, sy, "=", {theme.barrier, theme.bg});
    }
    for (Vec2i cell : lockdown) {
        int sx = 0;
        int sy = 0;
        if (screenPos(cell, sx, sy)) {
            frame.set(sx, sy, settings_.unicode ? "█" : "#", {theme.danger, theme.bg});
        }
    }
    // Decoy.
    if (game_->decoyActive()) {
        int sx = 0;
        int sy = 0;
        if (screenPos(game_->decoyCell(), sx, sy)) {
            frame.set(sx, sy, "@", {theme.accent, theme.panel});
        }
    }

    // Boss charge telegraph lines.
    for (const Enemy& e : game_->enemies()) {
        if (e.kind != EnemyKind::Boss || !e.active) continue;
        double cycle = std::fmod(e.phaseTimer, 9.0);
        if (cycle < 0.9 && e.state != EnemyState::Frightened &&
            e.state != EnemyState::Returning) {
            Dir d = e.mover.dir != Dir::None ? e.mover.dir : e.mover.desired;
            Vec2i cur = e.cell();
            for (int i = 1; i <= 5; ++i) {
                Vec2i n{cur.x + dirDelta(d).x * i, cur.y + dirDelta(d).y * i};
                int sx = 0;
                int sy = 0;
                if (!maze.inBounds(n) || !maze.traversable(n)) break;
                if (screenPos(n, sx, sy)) frame.set(sx, sy, "+", {theme.danger, theme.bg});
            }
        }
    }

    // Enemies.
    for (const Enemy& e : game_->enemies()) {
        if (!e.active) continue;
        Vec2i cell = e.cell();
        int sx = 0;
        int sy = 0;
        if (!screenPos(cell, sx, sy)) continue;
        if (e.kind == EnemyKind::Mimic && !e.revealed) {
            frame.set(sx, sy, "$", {theme.enemyMimic, theme.bg});
            continue;
        }
        if (!game_->enemyVisible(e)) continue;
        char glyph = enemyGlyph(e.kind);
        if (e.kind == EnemyKind::Phantom) {
            double cycle = std::fmod(e.phaseTimer, 8.0);
            if ((cycle > 5.8 && cycle <= 6.0) || e.ghosting) glyph = '!';
            if (e.ghosting) glyph = 'P';
        }
        int fg = enemyColor(e, theme);
        int bg = e.state == EnemyState::Stunned ? theme.panel : -1;
        frame.set(sx, sy, std::string(1, glyph), {fg, bg});
    }

    // Player.
    {
        int sx = 0;
        int sy = 0;
        Vec2i cell = player.cell();
        if (screenPos(cell, sx, sy)) {
            bool blinkOff = player.invulnTimer > 0.0 &&
                            static_cast<int>(elapsed_ * 6) % 2 == 0;
            int fg = blinkOff ? theme.dim : theme.player;
            frame.set(sx, sy, "@", {fg, theme.bg});
        }
    }

    // Danger border flash.
    double nearest = game_->nearestEnemyDistance();
    if (settings_.flashes && nearest <= 2.5 &&
        static_cast<int>(elapsed_ * 3) % 2 == 0 && game_->phase() == GamePhase::Playing) {
        CellStyle ds{theme.danger, theme.bg};
        for (int x = 0; x < w; ++x) {
            frame.set(x, 0, settings_.unicode ? "█" : "#", ds);
            frame.set(x, h - 1, settings_.unicode ? "█" : "#", ds);
        }
        for (int y = 0; y < h; ++y) {
            frame.set(0, y, settings_.unicode ? "█" : "#", ds);
            frame.set(w - 1, y, settings_.unicode ? "█" : "#", ds);
        }
    }

    if (wide) {
        int hudX = originX + viewW + panelGap;
        int hudY = originY;
        int hudH = std::max(10, viewH);
        drawHudPanel(frame, hudX, hudY, panelW, hudH, theme);
        std::string hints = "WASD/Arrows move  Space dash  E decoy  F wall  P pause  Q quit";
        frame.text(std::max(0, (w - displayWidth(hints)) / 2), std::min(h - 1, originY + viewH + 1),
                   hints, {theme.dim, theme.bg});
    } else {
        // Bottom HUD lines.
        int hudY = originY + viewH + 1;
        std::string livesText;
        for (int i = 0; i < game_->lives(); ++i) livesText += settings_.unicode ? "♥" : "H";
        std::string line1 = "Score " + std::to_string(game_->score()) + "  Lives " + livesText +
                            " (" + std::to_string(game_->lives()) + ")  Shards " +
                            std::to_string(game_->shardsRemaining()) + " left  Level " +
                            std::to_string(game_->level());
        int l1x = std::max(0, (w - displayWidth(line1)) / 2);
        frame.text(l1x, hudY, line1, {theme.text, theme.bg});
        double intensity = std::clamp(1.0 - nearest / 14.0, 0.0, 1.0);
        std::string line2 = "Heartbeat " + barText(intensity, 12, settings_.unicode) +
                            "  Dash " +
                            barText(1.0 - player.dashCooldown / (4.0 * game_->upgrades().dashCooldownMult), 6,
                                    settings_.unicode) +
                            "  Decoy " +
                            barText(1.0 - player.decoyCooldown / 12.0, 6, settings_.unicode) +
                            "  Wall " + barText(1.0 - player.wallCooldown / 10.0, 6, settings_.unicode);
        if (player.shieldCharges > 0) {
            line2 += "  Shield x" + std::to_string(player.shieldCharges);
        }
        if (player.speedTimer > 0) line2 += "  SPEED";
        if (player.magnetTimer > 0) line2 += "  MAGNET";
        if (player.mapTimer > 0) line2 += "  MAP";
        if (game_->frozen()) line2 += "  FROZEN!";
        frame.text(std::max(0, (w - displayWidth(line2)) / 2), hudY + 1, line2, {theme.text, theme.bg});
        std::string hints = "WASD/Arrows move  Space dash  E decoy  F wall  P pause  Q quit";
        std::string feedLine = hudFeed_.empty() ? hints : hudFeed_.back();
        frame.text(std::max(0, (w - displayWidth(feedLine)) / 2), hudY + 2, feedLine, {theme.dim, theme.bg});
        if (!compact && hudFeed_.size() > 1) {
            std::string prev = hudFeed_[hudFeed_.size() - 2];
            frame.text(std::max(0, (w - displayWidth(prev)) / 2), hudY + 3, prev, {theme.dim, theme.bg});
        }
    }

    // Bell when a hunter is very close (throttled by blink phase).
    if (settings_.bell && game_->phase() == GamePhase::Playing && nearest <= 3.0 &&
        static_cast<int>(elapsed_ * 2) % 2 == 0) {
        double whole = std::floor(elapsed_);
        if (whole != lastBellSecond_) {
            lastBellSecond_ = whole;
            renderer_.bell();
        }
    }

    // Level intro overlay.
    if (game_->phase() == GamePhase::Intro) {
        int pw = std::min(60, w - 4);
        int ph = 8;
        int px = std::max(0, (w - pw) / 2);
        int py = std::max(0, (h - ph) / 2);
        frame.fillRect(px, py, pw, ph, {theme.text, theme.panel});
        frame.box(px, py, pw, ph, theme, settings_.unicode);
        frame.centeredText(py + 1, "LEVEL " + std::to_string(game_->level()), {theme.accent, theme.bg});
        frame.centeredText(py + 2, levelEventName(game_->event()), {theme.danger, theme.bg});
        int lineY = py + 3;
        int nextY = lineY;
        drawWrapped(frame, px + 2, lineY, pw - 4,
                    "Collect every shard (.). Grab flares (*) to banish hunters.", {theme.text, theme.bg},
                    nextY);
        drawWrapped(frame, px + 2, nextY, pw - 4, "Watch for new hunters entering the maze...",
                    {theme.dim, theme.bg}, nextY);
        std::string shardLine = "Shards left: " + std::to_string(game_->shardsRemaining());
        frame.text(px + 2, std::min(py + ph - 2, nextY), shardLine, {theme.shard, theme.bg});
    }
}

void App::drawHudPanel(FrameBuffer& frame, int x, int y, int w, int h, const Theme& theme) {
    if (!game_) return;
    const PlayerState& player = game_->player();
    frame.fillRect(x, y, w, h, {theme.text, theme.hudBg});
    frame.box(x, y, w, h, theme, settings_.unicode);
    CellStyle label{theme.dim, theme.hudBg};
    CellStyle value{theme.text, theme.hudBg};
    int cy = y + 1;
    auto row = [&](const std::string& name, const std::string& val, CellStyle vstyle) {
        if (cy >= y + h - 1) return;
        vstyle.bg = theme.hudBg;
        frame.text(x + 2, cy, name, label);
        frame.text(x + w - 2 - displayWidth(val), cy, val, vstyle);
        ++cy;
    };
    auto heading = [&](const std::string& text) {
        if (cy >= y + h - 1) return;
        frame.text(x + 2, cy, text, {theme.accent, theme.hudBg, true, false, true});
        ++cy;
    };
    heading("RUN");
    row("Score", std::to_string(game_->score()), value);
    row("Level", std::to_string(game_->level()), value);
    {
        std::string livesText;
        for (int i = 0; i < game_->lives(); ++i) livesText += settings_.unicode ? "♥" : "H";
        row("Lives", livesText + " " + std::to_string(game_->lives()), {theme.danger, theme.bg});
    }
    row("Shards", std::to_string(game_->shardsRemaining()) + " left", {theme.shard, theme.bg});
    row("Event", levelEventName(game_->event()), {theme.danger, theme.bg});
    ++cy;
    heading("HEARTBEAT");
    double nearest = game_->nearestEnemyDistance();
    double intensity = std::clamp(1.0 - nearest / 14.0, 0.0, 1.0);
    {
        std::string bpm = std::to_string(static_cast<int>(55 + intensity * 95));
        row("Pulse", barText(intensity, 10, settings_.unicode), {theme.danger, theme.bg});
        row("BPM", bpm, value);
    }
    ++cy;
    heading("ABILITIES");
    row("Dash", barText(1.0 - player.dashCooldown / (4.0 * game_->upgrades().dashCooldownMult), 8,
                        settings_.unicode),
        {theme.accent, theme.bg});
    row("Decoy", barText(1.0 - player.decoyCooldown / 12.0, 8, settings_.unicode), {theme.accent, theme.bg});
    row("Wall", barText(1.0 - player.wallCooldown / 10.0, 8, settings_.unicode), {theme.accent, theme.bg});
    ++cy;
    heading("STATUS");
    bool anyStatus = false;
    if (player.shieldCharges > 0) {
        row("Shield", "x" + std::to_string(player.shieldCharges), {theme.itemShield, theme.bg});
        anyStatus = true;
    }
    if (player.speedTimer > 0) {
        row("Speed", secondsText(player.speedTimer), {theme.itemSpeed, theme.bg});
        anyStatus = true;
    }
    if (player.magnetTimer > 0) {
        row("Magnet", secondsText(player.magnetTimer), {theme.itemMagnet, theme.bg});
        anyStatus = true;
    }
    if (player.mapTimer > 0) {
        row("Map", secondsText(player.mapTimer), {theme.itemMap, theme.bg});
        anyStatus = true;
    }
    if (game_->frozen()) {
        row("Freeze", secondsText(game_->freezeTimer()), {theme.itemFreeze, theme.bg});
        anyStatus = true;
    }
    if (player.slowTimer > 0) {
        row("Slowed", secondsText(player.slowTimer), {theme.danger, theme.bg});
        anyStatus = true;
    }
    if (player.dashTimer > 0) {
        row("Dashing", "!", {theme.accent, theme.bg});
        anyStatus = true;
    }
    if (!anyStatus) row("Effects", "none", label);
    if (game_->decoyActive()) row("Decoy live", secondsText(2.0), value);
    ++cy;
    heading("FEED");
    for (const std::string& msg : hudFeed_) {
        if (cy >= y + h - 1) break;
        int nextY = cy;
        drawWrapped(frame, x + 2, cy, w - 4, msg, {theme.dim, theme.bg}, nextY);
        cy = nextY;
    }
    // Minimap occupies the remaining panel space when there is room.
    int remaining = (y + h - 1) - cy;
    if (remaining >= 8) {
        drawMinimap(frame, x + 1, cy + 1, w - 2, remaining - 1, theme);
    }
}

void App::drawMinimap(FrameBuffer& frame, int x, int y, int w, int h, const Theme& theme) {
    if (!game_ || w < 6 || h < 4) return;
    const Maze& maze = game_->maze();
    frame.text(x, y, "MINIMAP", {theme.accent, theme.bg});
    int my = y + 1;
    // Sample every other cell so the map fits the panel.
    for (int cy = 0; cy < maze.height && my < y + h; cy += 2, ++my) {
        for (int cx = 0; cx < maze.width && cx / 2 + x < x + w; cx += 2) {
            Vec2i cell{cx, cy};
            std::string glyph = " ";
            int fg = theme.floor;
            if (maze.at(cell) == Tile::Wall) {
                glyph = settings_.unicode ? "█" : "#";
                fg = theme.wall;
            } else if (game_->hasShard(cell) && game_->mapRevealActive()) {
                glyph = ".";
                fg = theme.shard;
            }
            frame.set(x + cx / 2, my, glyph, {fg, theme.bg});
        }
    }
    int px = x + game_->player().cell().x / 2;
    int py = my - (maze.height + 1) / 2 + game_->player().cell().y / 2;
    (void)py;
    if (px >= x && px < x + w) {
        int rowY = y + 1 + game_->player().cell().y / 2;
        if (rowY < y + h) frame.set(px, rowY, "@", {theme.player, theme.bg});
    }
    for (const Enemy& e : game_->enemies()) {
        if (!e.active || !game_->enemyVisible(e)) continue;
        int ex = x + e.cell().x / 2;
        int ey = y + 1 + e.cell().y / 2;
        if (ex >= x && ex < x + w && ey < y + h) {
            frame.set(ex, ey, std::string(1, enemyGlyph(e.kind)), {enemyColor(e, theme), theme.bg});
        }
    }
}

void App::drawCenterPanel(FrameBuffer& frame, int w, int h, const Theme& theme, int panelW,
                          int panelH) {
    panelW = std::max(20, std::min(panelW, w - 2));
    panelH = std::max(6, std::min(panelH, h - 2));
    int px = std::max(0, (w - panelW) / 2);
    int py = std::max(0, (h - panelH) / 2);
    frame.fillRect(px, py, panelW, panelH, {theme.text, theme.panelBg});
    frame.box(px, py, panelW, panelH, theme, settings_.unicode);
}

void App::drawMenuList(FrameBuffer& frame, int x, int y, const std::vector<std::string>& items,
                       int sel, const Theme& theme) {
    int maxW = 0;
    for (const auto& item : items) maxW = std::max(maxW, displayWidth(item) + 4);
    int cy = y;
    for (std::size_t i = 0; i < items.size(); ++i) {
        bool selected = static_cast<int>(i) == sel;
        std::string line = selected ? "> " + items[i] : "  " + items[i];
        if (selected) {
            frame.fillRect(x, cy, maxW + 2, 1, {theme.bg, theme.accent});
            frame.text(x, cy, line, {theme.bg, theme.accent, true, false, false});
        } else {
            frame.text(x, cy, line, {theme.text, theme.bg, false, false, false});
        }
        ++cy;
    }
}

void App::drawMainMenu(FrameBuffer& frame, int w, int h, const Theme& theme) {
    int titleY = std::max(1, h / 2 - 11);
    frame.centeredText(titleY, settings_.unicode ? "███  MAZERUNNER  ███" : "== MAZERUNNER ==",
                       {theme.accent, theme.bg, true, false, true});
    frame.centeredText(titleY + 1, settings_.unicode ? "Collect the light. Outrun the dark."
                                                     : "Collect the light. Outrun the dark.",
                       {theme.dim, theme.bg});
    frame.centeredText(titleY + 2,
                       "v" + std::string(MAZERUNNER_VERSION) + "  by Muhammad Fiaz",
                       {theme.text, theme.bg});
    std::string continueLabel = hasContinueSave() ? "Continue" : "Continue (no save)";
    std::vector<std::string> items{
        "New Game",       continueLabel, "Daily Run",   "Enter Seed", "Settings",
        "High Scores",    "Achievements", "Bestiary",   "How to Play", "About",
        "Quit",
    };
    int menuX = (w - 34) / 2;
    drawMenuList(frame, menuX, titleY + 4, items, menuSel_, theme);
    frame.centeredText(h - 2, "Arrows/WASD + Enter. Deep runs grow harder - and so do you.",
                       {theme.dim, theme.bg});
    if (toastTimer_ > 0.0) {
        frame.centeredText(h - 4, toastText_, {theme.danger, theme.bg});
    }
}

void App::drawPaused(FrameBuffer& frame, int w, int h, const Theme& theme) {
    int pw = std::min(34, w - 4);
    int ph = std::min(10, h - 2);
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int px = std::max(0, (w - pw) / 2);
    int py = std::max(0, (h - ph) / 2);
    frame.centeredText(py + 1, "PAUSED", {theme.accent, theme.bg});
    std::vector<std::string> items{"Resume", "Settings", "Restart Run", "Quit to Menu"};
    drawMenuList(frame, px + 4, py + 3, items, pauseSel_, theme);
}

void App::drawLevelComplete(FrameBuffer& frame, int w, int h, const Theme& theme) {
    if (!game_) return;
    int pw = std::min(56, w - 4);
    int ph = std::min(16, h - 2);
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int px = std::max(0, (w - pw) / 2);
    int py = std::max(0, (h - ph) / 2);
    frame.centeredText(py + 1, "LEVEL " + std::to_string(game_->level()) + " COMPLETE",
                       {theme.accent, theme.bg});
    const LevelStats& s = game_->levelStats();
    std::vector<std::pair<std::string, std::string>> rows{
        {"Shards", std::to_string(s.shards) + "  (+" + std::to_string(s.scoreFromShards) + ")"},
        {"Banishes", std::to_string(s.banishes) + "  (+" + std::to_string(s.scoreFromEnemies) + ")"},
        {"Treasures / Items", std::to_string(s.treasures) + " / " + std::to_string(s.items)},
        {"Time", secondsText(s.timeSeconds)},
        {"Bonuses", "+" + std::to_string(s.scoreFromBonuses)},
        {"Damage taken", s.tookDamage ? "Yes" : "None - flawless!"},
        {"Total score", std::to_string(game_->score())},
    };
    int cy = py + 3;
    for (const auto& [k, v] : rows) {
        if (cy >= py + ph - 2) break;
        frame.text(px + 4, cy, k, {theme.dim, theme.bg});
        int vx = px + pw - 4 - displayWidth(v);
        frame.text(std::max(px + 4, vx), cy, v, {theme.text, theme.bg});
        ++cy;
    }
    frame.centeredText(py + ph - 2, "Press ENTER to choose an upgrade", {theme.accent, theme.bg});
}

void App::drawUpgrade(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "LEVEL CLEAR - CHOOSE 1 UPGRADE", {theme.accent, theme.bg});
    frame.centeredText(2, "Deeper mazes grow harder. Pick wisely.", {theme.dim, theme.bg});
    if (!game_) return;
    auto offers = game_->upgradeOffers();
    int pw = std::min(60, w - 4);
    int ph = 5;
    int y0 = 4;
    for (std::size_t i = 0; i < offers.size(); ++i) {
        int y = y0 + static_cast<int>(i) * (ph + 1);
        int px = std::max(0, (w - pw) / 2);
        bool selected = static_cast<int>(i) == upgradeSel_;
        CellStyle bg{theme.text, selected ? theme.accent : theme.panel};
        frame.fillRect(px, y, pw, ph, bg);
        frame.box(px, y, pw, ph, theme, settings_.unicode);
        CellStyle head{selected ? theme.panel : theme.accent, selected ? theme.accent : theme.panel};
        frame.text(px + 2, y + 1,
                   "[" + std::to_string(i + 1) + "] " + offers[i].name, head);
        int nextY = y + 2;
        drawWrapped(frame, px + 2, y + 2, pw - 4, offers[i].description,
                    {selected ? theme.panel : theme.text, selected ? theme.accent : theme.panel},
                    nextY);
    }
    frame.centeredText(std::min(h - 2, y0 + static_cast<int>(offers.size()) * (ph + 1) + 1),
                       "Arrows or 1-3, then ENTER", {theme.dim, theme.bg});
    frame.centeredText(h - 1, "Run score: " + std::to_string(game_->score()) +
                                  "  Lives: " + std::to_string(game_->lives()),
                       {theme.text, theme.bg});
}

void App::drawGameOver(FrameBuffer& frame, int w, int h, const Theme& theme) {
    int pw = std::min(58, w - 4);
    int ph = std::min(20, h - 2);
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int px = std::max(0, (w - pw) / 2);
    int py = std::max(0, (h - ph) / 2);
    frame.centeredText(py + 1, "THE DARK KEEPS THIS RUN", {theme.danger, theme.bg});
    if (!game_) return;
    const RunStats& s = game_->runStats();
    std::vector<std::pair<std::string, std::string>> rows{
        {"Final score", std::to_string(game_->score())},
        {"Level reached", std::to_string(game_->level())},
        {"Levels cleared", std::to_string(s.levelsCleared)},
        {"Shards collected", std::to_string(s.shards)},
        {"Hunters banished", std::to_string(s.banishes)},
        {"Treasures", std::to_string(s.treasures)},
        {"Best combo", "x" + std::to_string(s.bestCombo)},
        {"Run time", secondsText(s.timeSeconds)},
    };
    int cy = py + 3;
    for (const auto& [k, v] : rows) {
        frame.text(px + 5, cy, k, {theme.dim, theme.bg});
        frame.text(px + pw - 5 - displayWidth(v), cy, v, {theme.text, theme.bg});
        ++cy;
    }
    frame.centeredText(cy + 1, "Score saved to local high scores.", {theme.dim, theme.bg});
    std::vector<std::string> items{"Replay Same Seed (instant)", "New Random Run", "Main Menu"};
    drawMenuList(frame, px + 6, cy + 3, items, gameOverSel_, theme);
    frame.centeredText(py + ph - 2, "Press ENTER", {theme.accent, theme.bg});
}

void App::drawSettings(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "SETTINGS", {theme.accent, theme.bg, true, false});
    static const std::vector<std::string> labels{
        "Difficulty",      "Player name",     "Dash key",        "Decoy key",
        "Wall key",        "Pause key",       "Theme",           "Wall style",
        "Terminal bell",   "Danger flashes",  "Unicode glyphs",  "Color",
        "Reset progress",  "Back",
    };
    int pw = 58;
    int px = (w - pw) / 2;
    int y0 = 4;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        bool selected = static_cast<int>(i) == settingsSel_;
        CellStyle style = selected ? CellStyle{theme.panel, theme.accent}
                                   : CellStyle{theme.text, theme.bg};
        if (selected) frame.fillRect(px, y0 + static_cast<int>(i), pw, 1, {theme.text, theme.accent});
        frame.text(px + 2, y0 + static_cast<int>(i), (selected ? "> " : "  ") + labels[i], style);
        std::string value = settingsRowValue(static_cast<int>(i));
        if (static_cast<int>(i) == keyCaptureRow_) value = "press a key... (Esc cancels)";
        if (!value.empty()) {
            frame.text(px + pw - 2 - displayWidth(value), y0 + static_cast<int>(i), value, style);
        }
    }
    frame.centeredText(y0 + static_cast<int>(labels.size()) + 2,
                       "Left/Right change values. Enter edits names and keys.", {theme.dim, theme.bg});
    frame.centeredText(h - 2, "Saved automatically to settings.txt",
                       {theme.dim, theme.bg});
}

void App::drawHighScores(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "HIGH SCORES", {theme.accent, theme.bg, true, false});
    if (scores_.empty()) {
        frame.centeredText(h / 2, "No scores yet. Your first run awaits.", {theme.text, theme.bg});
    } else {
        int pw = 56;
        int px = (w - pw) / 2;
        int y = 4;
        frame.text(px, y, " #   Name            Score     Level   Shards", {theme.dim, theme.bg});
        ++y;
        int rank = 1;
        for (const HighScore& s : scores_) {
            std::string name = s.name;
            if (name.size() > 16) name.resize(16);
            std::ostringstream line;
            line << rank << ".  " << name;
            frame.text(px + 2, y, line.str(), {rank == 1 ? theme.accent : theme.text, theme.bg});
            frame.text(px + 22, y, std::to_string(s.score), {theme.text, theme.bg});
            frame.text(px + 34, y, std::to_string(s.level), {theme.text, theme.bg});
            frame.text(px + 42, y, std::to_string(s.shards), {theme.text, theme.bg});
            ++y;
            ++rank;
        }
    }
    frame.centeredText(h - 2, "ENTER / ESC to return", {theme.dim, theme.bg});
}

void App::drawAchievements(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "ACHIEVEMENTS", {theme.accent, theme.bg, true, false});
    // Rebuild definitions locally (kept in sync with app.cpp).
    struct Def {
        const char* id;
        const char* name;
        const char* desc;
    };
    static const std::vector<Def> defs{
        {"first-shard", "First Light", "Collect your first shard."},
        {"shards-100", "Shard Gatherer", "Collect 100 shards over your runs."},
        {"shards-500", "Shard Cartographer", "Collect 500 shards over your runs."},
        {"banish-1", "Banisher", "Banish a frightened hunter."},
        {"banish-25", "Hunter's Bane", "Banish 25 hunters over your runs."},
        {"combo-4", "Chain Reaction", "Chain 4 banishes on one flare."},
        {"level-5", "Deeper", "Reach level 5."},
        {"level-10", "Into the Deep", "Reach level 10."},
        {"boss-slayer", "Boss Slayer", "Banish the Warden-Boss completely."},
        {"survivor", "Untouched", "Clear a level without taking damage."},
        {"treasure-10", "Gold Rush Heart", "Collect 10 bonus treasures."},
        {"daily", "Daily Runner", "Start a Daily Run."},
        {"marathon", "Marathon", "Survive 10 minutes in one run."},
    };
    int pw = 64;
    int px = (w - pw) / 2;
    int y = 4;
    int unlocked = 0;
    for (const auto& d : defs) {
        bool has = progress_.achievements.contains(d.id);
        if (has) ++unlocked;
        CellStyle style = has ? CellStyle{theme.accent, theme.bg} : CellStyle{theme.dim, theme.bg};
        frame.text(px, y, has ? "[x] " : "[ ] ", style);
        frame.text(px + 4, y, std::string(d.name) + " - " + d.desc, style);
        ++y;
    }
    frame.centeredText(y + 1, std::to_string(unlocked) + " / " + std::to_string(defs.size()) +
                                  " unlocked   Lifetime shards: " +
                                  std::to_string(progress_.lifetimeShards),
                       {theme.text, theme.bg});
    frame.centeredText(h - 2, "ENTER / ESC to return", {theme.dim, theme.bg});
}

void App::drawBestiary(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "BESTIARY", {theme.accent, theme.bg, true, false});
    std::vector<EnemyKind> kinds{EnemyKind::Hunter, EnemyKind::Ambusher, EnemyKind::Stalker,
                                 EnemyKind::Warden, EnemyKind::Phantom, EnemyKind::Mimic,
                                 EnemyKind::Crawler, EnemyKind::Twin, EnemyKind::Boss};
    int pw = 76;
    if (pw > w - 4) pw = w - 4;
    int px = (w - pw) / 2;
    int y = 3;
    for (EnemyKind kind : kinds) {
        bool seen = progress_.seenEnemies.contains(enemyName(kind));
        CellStyle style = seen ? CellStyle{theme.text, theme.bg} : CellStyle{theme.dim, theme.bg};
        std::string head = seen ? (std::string(1, enemyGlyph(kind)) + " " + enemyName(kind))
                                : "? Unknown hunter";
        frame.text(px, y, head, {seen ? theme.danger : theme.dim, theme.bg});
        ++y;
        int nextY = y;
        if (seen) {
            drawWrapped(frame, px + 4, y, pw - 4, enemyDescription(kind), style, nextY);
            y = nextY;
            drawWrapped(frame, px + 4, y, pw - 4, "Tip: " + enemyTip(kind), {theme.dim, theme.bg}, nextY);
            y = nextY;
        }
        ++y;
        if (y > h - 5) break;
    }
    frame.centeredText(h - 2, "Hunters are revealed here once encountered. ENTER / ESC to return",
                       {theme.dim, theme.bg});
}

void App::drawHowToPlay(FrameBuffer& frame, int w, int h, const Theme& theme) {
    frame.centeredText(1, "HOW TO PLAY", {theme.accent, theme.bg, true, false});
    int pw = 70;
    if (pw > w - 6) pw = w - 6;
    int px = (w - pw) / 2;
    int y = 3;
    auto para = [&](const std::string& text, CellStyle style) {
        int nextY = y;
        drawWrapped(frame, px, y, pw, text, style, nextY);
        y = nextY + 1;
    };
    para("You are @. Collect every light shard (.) to clear the level, then choose 1 of 3 upgrades and descend into a harder maze. There is no final level - survive as deep as you can. Flares (*) frighten hunters: touch them while frightened to banish them for combo points (200, 400, 800, 1600).", {theme.text, theme.bg});
    para("Controls: WASD or arrow keys move (turns are buffered - tap a direction early and you will turn at the next junction). Dash: " + settings_.dashKey + " (Space). Decoy: " + settings_.decoyKey + " (E). Temporary wall behind you: " + settings_.wallKey + " (F). Pause: " + settings_.pauseKey + " or Esc. Quit to menu: Q.", {theme.text, theme.bg});
    para("Pickups: D shield (blocks one catch), > speed burst, I freeze all hunters, G shard magnet, R map reveal, L extra life, ? story notes. Bonus treasure ($) appears for a few seconds - grab it fast. Beware traps (^) and Crawler slime (~): both slow you down. Use wrap tunnels at the maze edges and portal pairs (O) wisely.", {theme.text, theme.bg});
    para("The heartbeat meter rises as the nearest hunter closes in. During BLACKOUT events your light shrinks. LOCKDOWN seals parts of the maze for a while. SHIFTING WALLS rearrange the maze - stay alert. GOLD RUSH doubles shard value and triples treasure.", {theme.text, theme.bg});
    para("Each hunter fights differently - open the Bestiary after you meet them. The Boss (B) appears every 5th level: lure its charge into a wall to stun it, or burn a flare, then banish it three times.", {theme.text, theme.bg});
    frame.centeredText(h - 2, "ENTER / ESC to return", {theme.dim, theme.bg});
}

void App::drawAbout(FrameBuffer& frame, int w, int h, const Theme& theme) {
    (void)w;
    frame.centeredText(2, "MAZERUNNER", {theme.accent, theme.bg, true, false});
    frame.centeredText(4, "Version " + std::string(MAZERUNNER_VERSION), {theme.text, theme.bg});
    frame.centeredText(5, "A terminal-based 2D retro-style arcade macro game.", {theme.text, theme.bg});
    frame.centeredText(7, "Copyright (C) 2023 Muhammad Fiaz", {theme.text, theme.bg});
    frame.centeredText(8, "Author: Muhammad Fiaz", {theme.text, theme.bg});
    frame.centeredText(9, "License: GPL-3.0-only (see LICENSE)", {theme.dim, theme.bg});
    frame.centeredText(11, "Collect every shard, banish the hunters, go deeper.", {theme.text, theme.bg});
    frame.centeredText(h - 2, "ENTER / ESC to return", {theme.dim, theme.bg});
}

void App::drawTextEntry(FrameBuffer& frame, int w, int h, const Theme& theme) {
    int pw = std::min(56, w - 4);
    int ph = 8;
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int py = std::max(0, (h - ph) / 2);
    if (textPurpose_ == TextPurpose::Seed) {
        frame.centeredText(py + 1, "ENTER SEED", {theme.accent, theme.bg});
        frame.centeredText(py + 2, "Same seed, same maze. Blank = random.", {theme.dim, theme.bg});
    } else {
        frame.centeredText(py + 1, "PLAYER NAME", {theme.accent, theme.bg});
        frame.centeredText(py + 2, "Shown in the high scores.", {theme.dim, theme.bg});
    }
    std::string shown = textInput_ + "_";
    frame.centeredText(py + 4, shown, {theme.text, theme.bg});
    frame.centeredText(py + 6, "ENTER confirm   ESC cancel", {theme.dim, theme.bg});
}

void App::drawNote(FrameBuffer& frame, int w, int h, const Theme& theme) {
    if (!game_ || !game_->pendingNote()) return;
    int pw = std::min(62, w - 4);
    int ph = std::min(12, h - 2);
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int px = std::max(0, (w - pw) / 2);
    int py = std::max(0, (h - ph) / 2);
    frame.centeredText(py + 1, "STORY NOTE", {theme.accent, theme.bg});
    int nextY = py + 3;
    drawWrapped(frame, px + 6, py + 3, pw - 12, *game_->pendingNote(), {theme.text, theme.bg}, nextY);
    frame.centeredText(py + ph - 2, "Press ENTER to continue", {theme.accent, theme.bg});
}

void App::drawConfirm(FrameBuffer& frame, int w, int h, const Theme& theme) {
    int pw = std::min(60, w - 4);
    int ph = std::min(10, h - 2);
    drawCenterPanel(frame, w, h, theme, pw, ph);
    int px = std::max(0, (w - pw) / 2);
    int py = std::max(0, (h - ph) / 2);
    frame.centeredText(py + 1, "ARE YOU SURE?", {theme.accent, theme.bg});
    int nextY = py + 2;
    drawWrapped(frame, px + 6, py + 2, pw - 12, confirmText_, {theme.text, theme.bg}, nextY);
    std::vector<std::string> items{"Yes", "No"};
    drawMenuList(frame, px + 6, py + 5, items, confirmSel_, theme);
}

} // namespace mr

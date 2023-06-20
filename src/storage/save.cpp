// SPDX-License-Identifier: GPL-3.0-only
#include "save.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace mr {
namespace {

std::string readFileText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::expected<void, std::string> writeAtomic(const std::filesystem::path& path,
                                             const std::string& content) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return std::unexpected<std::string>("cannot create data directory");
    auto tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected<std::string>("cannot write temporary save file");
        out << content;
        out.flush();
        if (!out) return std::unexpected<std::string>("failed writing save file");
    }
    std::filesystem::remove(path, ec);
    ec.clear();
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::error_code ec2;
        std::filesystem::remove(tmp, ec2);
        return std::unexpected<std::string>("cannot replace save file");
    }
    return {};
}

std::vector<std::pair<std::string, std::string>> parseKeyValues(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto pos = line.find('=');
        if (pos == std::string::npos || pos == 0) continue;
        out.push_back({line.substr(0, pos), line.substr(pos + 1)});
    }
    return out;
}

const std::string* findValue(const std::vector<std::pair<std::string, std::string>>& kv,
                             const std::string& key) {
    for (const auto& [k, v] : kv) {
        if (k == key) return &v;
    }
    return nullptr;
}

bool parseLongStrict(const std::string& s, long& out) {
    if (s.empty()) return false;
    try {
        std::size_t used = 0;
        long v = std::stol(s, &used);
        if (used != s.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

std::string getOr(const std::vector<std::pair<std::string, std::string>>& kv,
                  const std::string& key, const std::string& fallback) {
    const std::string* v = findValue(kv, key);
    return v ? *v : fallback;
}

bool getBool(const std::vector<std::pair<std::string, std::string>>& kv, const std::string& key,
             bool fallback) {
    const std::string* v = findValue(kv, key);
    if (!v) return fallback;
    return *v == "1" || *v == "true";
}

long getLong(const std::vector<std::pair<std::string, std::string>>& kv, const std::string& key,
             long fallback) {
    const std::string* v = findValue(kv, key);
    long out = fallback;
    if (v && parseLongStrict(*v, out)) return out;
    return fallback;
}

std::string boolStr(bool b) { return b ? "1" : "0"; }

void backupCorrupt(const std::filesystem::path& path) {
    std::error_code ec;
    auto bak = path;
    bak += ".bak";
    std::filesystem::rename(path, bak, ec);
    if (ec) std::filesystem::remove(path, ec);
}

std::filesystem::path homeDir() {
    const char* home = std::getenv("HOME");
    if (home && *home) return home;
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) return profile;
    return ".";
}

} // namespace

std::string sanitizeName(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (c == '\n' || c == '\r' || c == '=' || c == '|' || c == '\0') continue;
        out.push_back(c);
    }
    if (out.size() > 24) out.resize(24);
    if (out.empty()) out = "Runner";
    return out;
}

std::filesystem::path defaultDataDir() {
    if (const char* env = std::getenv("MAZERUNNER_DATA_DIR"); env && *env) {
        return std::filesystem::path(env);
    }
#if defined(_WIN32)
    if (const char* local = std::getenv("LOCALAPPDATA"); local && *local) {
        return std::filesystem::path(local) / "MazeRunner";
    }
    return homeDir() / "AppData" / "Local" / "MazeRunner";
#elif defined(__APPLE__)
    return homeDir() / "Library" / "Application Support" / "MazeRunner";
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        return std::filesystem::path(xdg) / "mazerunner";
    }
    return homeDir() / ".local" / "share" / "mazerunner";
#endif
}

SaveStore::SaveStore(std::filesystem::path dataDir) : dir_(std::move(dataDir)) {}

Settings SaveStore::loadSettings() const {
    auto path = settingsPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return Settings{};
    std::string text = readFileText(path);
    auto kv = parseKeyValues(text);
    const std::string* version = findValue(kv, "version");
    long ver = 0;
    if (!version || !parseLongStrict(*version, ver) || ver != kSaveVersion) {
        backupCorrupt(path);
        return Settings{};
    }
    Settings s;
    s.playerName = sanitizeName(getOr(kv, "playerName", "Runner"));
    std::string diff = getOr(kv, "difficulty", "Normal");
    if (diff == "Relaxed") s.difficulty = Difficulty::Relaxed;
    else if (diff == "Hardcore") s.difficulty = Difficulty::Hardcore;
    else s.difficulty = Difficulty::Normal;
    std::string theme = getOr(kv, "theme", "Ember");
    if (theme == "Spectre") s.theme = ThemeKind::Spectre;
    else if (theme == "Mono") s.theme = ThemeKind::Mono;
    std::string wall = getOr(kv, "wallStyle", "Block");
    if (wall == "Classic") s.wallStyle = WallStyle::Classic;
    else if (wall == "Box") s.wallStyle = WallStyle::Box;
    else if (wall == "Hatch") s.wallStyle = WallStyle::Hatch;
    s.bell = getBool(kv, "bell", true);
    s.flashes = getBool(kv, "flashes", true);
    s.unicode = getBool(kv, "unicode", true);
    s.color = getBool(kv, "color", true);
    s.dashKey = getOr(kv, "dashKey", "Space");
    s.decoyKey = getOr(kv, "decoyKey", "E");
    s.wallKey = getOr(kv, "wallKey", "F");
    s.pauseKey = getOr(kv, "pauseKey", "P");
    return s;
}

std::expected<void, std::string> SaveStore::saveSettings(const Settings& s) const {
    std::ostringstream out;
    out << "version=" << kSaveVersion << "\n";
    out << "playerName=" << sanitizeName(s.playerName) << "\n";
    out << "difficulty=" << difficultyName(s.difficulty) << "\n";
    out << "theme=" << themeName(s.theme) << "\n";
    out << "wallStyle=" << wallStyleName(s.wallStyle) << "\n";
    out << "bell=" << boolStr(s.bell) << "\n";
    out << "flashes=" << boolStr(s.flashes) << "\n";
    out << "unicode=" << boolStr(s.unicode) << "\n";
    out << "color=" << boolStr(s.color) << "\n";
    out << "dashKey=" << s.dashKey << "\n";
    out << "decoyKey=" << s.decoyKey << "\n";
    out << "wallKey=" << s.wallKey << "\n";
    out << "pauseKey=" << s.pauseKey << "\n";
    return writeAtomic(settingsPath(), out.str());
}

std::vector<HighScore> SaveStore::loadHighScores() const {
    auto path = highScoresPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return {};
    std::string text = readFileText(path);
    std::vector<HighScore> out;
    std::istringstream lines(text);
    std::string line;
    bool anyValid = false;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        // name|score|level|shards
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (true) {
            auto pos = line.find('|', start);
            if (pos == std::string::npos) {
                parts.push_back(line.substr(start));
                break;
            }
            parts.push_back(line.substr(start, pos - start));
            start = pos + 1;
        }
        if (parts.size() != 4) continue;
        long score = 0;
        long level = 0;
        long shards = 0;
        if (!parseLongStrict(parts[1], score) || !parseLongStrict(parts[2], level) ||
            !parseLongStrict(parts[3], shards)) {
            continue;
        }
        HighScore hs;
        hs.name = sanitizeName(parts[0]);
        hs.score = score;
        hs.level = static_cast<int>(level);
        hs.shards = shards;
        out.push_back(hs);
        anyValid = true;
    }
    if (!anyValid && !text.empty()) {
        // A file that exists but contains nothing recognisable is corrupt
        // only if it has non-whitespace content other than a header comment.
        bool onlyComments = true;
        std::istringstream check(text);
        std::string l;
        while (std::getline(check, l)) {
            if (!l.empty() && l[0] != '#') onlyComments = false;
        }
        if (!onlyComments) backupCorrupt(path);
        return {};
    }
    std::sort(out.begin(), out.end(), [](const HighScore& a, const HighScore& b) {
        return a.score > b.score;
    });
    if (out.size() > 10) out.resize(10);
    return out;
}

std::expected<void, std::string> SaveStore::addHighScore(const HighScore& entry) const {
    auto scores = loadHighScores();
    scores.push_back(entry);
    std::sort(scores.begin(), scores.end(), [](const HighScore& a, const HighScore& b) {
        return a.score > b.score;
    });
    if (scores.size() > 10) scores.resize(10);
    std::ostringstream out;
    out << "# MazeRunner high scores (name|score|level|shards)\n";
    for (const auto& s : scores) {
        out << sanitizeName(s.name) << "|" << s.score << "|" << s.level << "|" << s.shards
            << "\n";
    }
    return writeAtomic(highScoresPath(), out.str());
}

std::expected<void, std::string> SaveStore::clearHighScores() const {
    std::error_code ec;
    std::filesystem::remove(highScoresPath(), ec);
    return {};
}

ProgressData SaveStore::loadProgress() const {
    auto path = progressPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return ProgressData{};
    auto kv = parseKeyValues(readFileText(path));
    const std::string* version = findValue(kv, "version");
    long ver = 0;
    if (!version || !parseLongStrict(*version, ver) || ver != kSaveVersion) {
        backupCorrupt(path);
        return ProgressData{};
    }
    ProgressData p;
    p.lifetimeShards = getLong(kv, "lifetimeShards", 0);
    p.lifetimeBanishes = getLong(kv, "lifetimeBanishes", 0);
    p.lifetimeTreasures = getLong(kv, "lifetimeTreasures", 0);
    p.gamesPlayed = getLong(kv, "gamesPlayed", 0);
    p.bestLevelEver = static_cast<int>(getLong(kv, "bestLevelEver", 0));
    p.bestScoreEver = getLong(kv, "bestScoreEver", 0);
    for (const auto& [k, v] : kv) {
        if (k == "achievement" && !v.empty()) p.achievements.insert(v);
        if (k == "seenEnemy" && !v.empty()) p.seenEnemies.insert(v);
    }
    return p;
}

std::expected<void, std::string> SaveStore::saveProgress(const ProgressData& p) const {
    std::ostringstream out;
    out << "version=" << kSaveVersion << "\n";
    out << "lifetimeShards=" << p.lifetimeShards << "\n";
    out << "lifetimeBanishes=" << p.lifetimeBanishes << "\n";
    out << "lifetimeTreasures=" << p.lifetimeTreasures << "\n";
    out << "gamesPlayed=" << p.gamesPlayed << "\n";
    out << "bestLevelEver=" << p.bestLevelEver << "\n";
    out << "bestScoreEver=" << p.bestScoreEver << "\n";
    for (const auto& a : p.achievements) out << "achievement=" << a << "\n";
    for (const auto& e : p.seenEnemies) out << "seenEnemy=" << e << "\n";
    return writeAtomic(progressPath(), out.str());
}

std::expected<RunData, std::string> SaveStore::loadRun() const {
    auto path = runPath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return std::unexpected<std::string>("no saved run");
    auto kv = parseKeyValues(readFileText(path));
    const std::string* version = findValue(kv, "version");
    long ver = 0;
    if (!version || !parseLongStrict(*version, ver) || ver != kSaveVersion) {
        backupCorrupt(path);
        return std::unexpected<std::string>("saved run is corrupted (backed up as .bak)");
    }
    RunData r;
    long seed = 0;
    if (findValue(kv, "seed") && parseLongStrict(*findValue(kv, "seed"), seed)) {
        r.seed = static_cast<std::uint64_t>(seed);
    } else {
        return std::unexpected<std::string>("saved run is corrupted (missing seed)");
    }
    // Seeds above INT64 are stored as unsigned decimal in the seedText key.
    if (const std::string* seedText = findValue(kv, "seedText")) {
        try {
            r.seed = static_cast<std::uint64_t>(std::stoull(*seedText));
        } catch (...) {
            return std::unexpected<std::string>("saved run is corrupted (bad seed)");
        }
    }
    r.level = std::max(1, static_cast<int>(getLong(kv, "level", 1)));
    r.score = getLong(kv, "score", 0);
    r.lives = std::max(1, static_cast<int>(getLong(kv, "lives", 3)));
    r.runShards = getLong(kv, "runShards", 0);
    r.runBanishes = getLong(kv, "runBanishes", 0);
    r.runTreasures = getLong(kv, "runTreasures", 0);
    r.runItems = getLong(kv, "runItems", 0);
    r.levelsCleared = getLong(kv, "levelsCleared", 0);
    {
        const std::string* t = findValue(kv, "runTimeSeconds");
        if (t) {
            try {
                r.runTimeSeconds = std::stod(*t);
            } catch (...) {
                r.runTimeSeconds = 0.0;
            }
        }
    }
    r.bestCombo = static_cast<int>(getLong(kv, "bestCombo", 0));
    r.hadNoDamageLevel = getBool(kv, "hadNoDamageLevel", false);
    for (const auto& [k, v] : kv) {
        if (k == "upgrade" && !v.empty()) r.upgradeIds.push_back(v);
    }
    return r;
}

std::expected<void, std::string> SaveStore::saveRun(const RunData& r) const {
    std::ostringstream out;
    out << "version=" << kSaveVersion << "\n";
    out << "seed=" << static_cast<long>(r.seed) << "\n";
    out << "seedText=" << r.seed << "\n";
    out << "level=" << r.level << "\n";
    out << "score=" << r.score << "\n";
    out << "lives=" << r.lives << "\n";
    out << "runShards=" << r.runShards << "\n";
    out << "runBanishes=" << r.runBanishes << "\n";
    out << "runTreasures=" << r.runTreasures << "\n";
    out << "runItems=" << r.runItems << "\n";
    out << "levelsCleared=" << r.levelsCleared << "\n";
    out << "runTimeSeconds=" << r.runTimeSeconds << "\n";
    out << "bestCombo=" << r.bestCombo << "\n";
    out << "hadNoDamageLevel=" << boolStr(r.hadNoDamageLevel) << "\n";
    for (const auto& id : r.upgradeIds) out << "upgrade=" << id << "\n";
    return writeAtomic(runPath(), out.str());
}

std::expected<void, std::string> SaveStore::clearRun() const {
    std::error_code ec;
    std::filesystem::remove(runPath(), ec);
    return {};
}

bool SaveStore::hasRun() const {
    std::error_code ec;
    return std::filesystem::exists(runPath(), ec);
}

} // namespace mr

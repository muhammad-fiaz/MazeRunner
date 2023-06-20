// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace mr {

enum class KeyKind : std::uint8_t {
    Char,
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
    Escape,
    Enter,
    Backspace,
    Tab,
    CtrlC,
    Unknown
};

struct KeyEvent {
    KeyKind kind = KeyKind::Unknown;
    char ch = '\0'; // lowercase letter/digit/punctuation for Char keys
};

// Terminal abstraction. Implementations own raw-mode setup and restore the
// terminal in their destructor (RAII), including on exceptions.
class Terminal {
public:
    virtual ~Terminal() = default;
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;
    Terminal() = default;

    virtual bool init(std::string& error) = 0;
    virtual std::optional<KeyEvent> pollKey() = 0;
    virtual std::pair<int, int> size() const = 0;
    virtual void write(std::string_view text) = 0;
    virtual void bell() = 0;

    static std::unique_ptr<Terminal> create();
};

} // namespace mr

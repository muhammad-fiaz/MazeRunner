// SPDX-License-Identifier: GPL-3.0-only
#include "terminal.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace mr {
namespace {

#if defined(_WIN32)
class WindowsTerminal final : public Terminal {
public:
    ~WindowsTerminal() override { restore(); }

    bool init(std::string& error) override {
        in_ = GetStdHandle(STD_INPUT_HANDLE);
        out_ = GetStdHandle(STD_OUTPUT_HANDLE);
        if (in_ == INVALID_HANDLE_VALUE || out_ == INVALID_HANDLE_VALUE) {
            error = "no console available";
            return false;
        }
        if (!GetConsoleMode(in_, &inOrig_)) {
            error = "cannot query console input mode";
            return false;
        }
        if (!GetConsoleMode(out_, &outOrig_)) {
            error = "cannot query console output mode";
            return false;
        }
        outCpOrig_ = GetConsoleOutputCP();
        inCpOrig_ = GetConsoleCP();
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
        // Raw-ish input: no echo/line editing, keys arrive as records.
        DWORD inMode = inOrig_;
        inMode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT);
        inMode |= ENABLE_WINDOW_INPUT;
        if (!SetConsoleMode(in_, inMode)) {
            SetConsoleOutputCP(outCpOrig_);
            SetConsoleCP(inCpOrig_);
            error = "cannot set raw console input mode";
            return false;
        }
        DWORD outMode = outOrig_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING |
                        DISABLE_NEWLINE_AUTO_RETURN;
        if (!SetConsoleMode(out_, outMode)) {
            SetConsoleMode(in_, inOrig_);
            SetConsoleOutputCP(outCpOrig_);
            SetConsoleCP(inCpOrig_);
            error = "cannot enable VT processing";
            return false;
        }
        active_ = true;
        write("\033[?1049h\033[?25l\033[2J\033[H");
        return true;
    }

    std::optional<KeyEvent> pollKey() override {
        if (!queued_.empty()) {
            KeyEvent ev = queued_.front();
            queued_.pop_front();
            return ev;
        }
        DWORD avail = 0;
        if (!GetNumberOfConsoleInputEvents(in_, &avail) || avail == 0) return std::nullopt;
        INPUT_RECORD rec{};
        DWORD read = 0;
        if (!ReadConsoleInputW(in_, &rec, 1, &read) || read == 0) return std::nullopt;
        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            return KeyEvent{KeyKind::Unknown, '\0'};
        }
        if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown) return std::nullopt;
        WORD vk = rec.Event.KeyEvent.wVirtualKeyCode;
        if ((rec.Event.KeyEvent.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0 &&
            vk == 'C') {
            return KeyEvent{KeyKind::CtrlC, '\0'};
        }
        switch (vk) {
            case VK_UP: return KeyEvent{KeyKind::ArrowUp, '\0'};
            case VK_DOWN: return KeyEvent{KeyKind::ArrowDown, '\0'};
            case VK_LEFT: return KeyEvent{KeyKind::ArrowLeft, '\0'};
            case VK_RIGHT: return KeyEvent{KeyKind::ArrowRight, '\0'};
            case VK_ESCAPE: return KeyEvent{KeyKind::Escape, '\0'};
            case VK_RETURN: return KeyEvent{KeyKind::Enter, '\0'};
            case VK_BACK: return KeyEvent{KeyKind::Backspace, '\0'};
            case VK_TAB: return KeyEvent{KeyKind::Tab, '\0'};
            case VK_SPACE: return KeyEvent{KeyKind::Char, ' '};
            default: break;
        }
        WCHAR wc = rec.Event.KeyEvent.uChar.UnicodeChar;
        if (wc >= 32 && wc < 127) {
            char c = static_cast<char>(wc);
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            return KeyEvent{KeyKind::Char, c};
        }
        return KeyEvent{KeyKind::Unknown, '\0'};
    }

    std::pair<int, int> size() const override {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(out_, &info)) {
            int w = static_cast<int>(info.srWindow.Right - info.srWindow.Left + 1);
            int h = static_cast<int>(info.srWindow.Bottom - info.srWindow.Top + 1);
            if (w > 0 && h > 0) return {w, h};
        }
        return {80, 24};
    }

    void write(std::string_view text) override {
        if (text.empty()) return;
        DWORD written = 0;
        WriteFile(out_, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    }

    void bell() override { write("\a"); }

private:
    void restore() {
        if (!active_) return;
        write("\033[?25h\033[?1049l\033[0m");
        SetConsoleMode(in_, inOrig_);
        SetConsoleMode(out_, outOrig_);
        SetConsoleOutputCP(outCpOrig_);
        SetConsoleCP(inCpOrig_);
        active_ = false;
    }

    HANDLE in_ = INVALID_HANDLE_VALUE;
    HANDLE out_ = INVALID_HANDLE_VALUE;
    DWORD inOrig_ = 0;
    DWORD outOrig_ = 0;
    UINT inCpOrig_ = 0;
    UINT outCpOrig_ = 0;
    bool active_ = false;
    std::deque<KeyEvent> queued_;
};

#else
std::atomic<bool> gResized{false};
void onWinch(int) { gResized.store(true, std::memory_order_relaxed); }

class PosixTerminal final : public Terminal {
public:
    ~PosixTerminal() override { restore(); }

    bool init(std::string& error) override {
        if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
            error = "stdin/stdout is not a terminal";
            return false;
        }
        if (tcgetattr(STDIN_FILENO, &orig_) != 0) {
            error = "tcgetattr failed";
            return false;
        }
        struct termios raw = orig_;
        raw.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON | IEXTEN | ISIG));
        raw.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL | BRKINT | INPCK | ISTRIP));
        raw.c_oflag &= static_cast<tcflag_t>(~OPOST);
        raw.c_cflag |= CS8;
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
            error = "tcsetattr failed";
            return false;
        }
        struct sigaction sa{};
        sa.sa_handler = onWinch;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGWINCH, &sa, &origWinch_);
        active_ = true;
        write("\033[?1049h\033[?25l\033[2J\033[H");
        return true;
    }

    std::optional<KeyEvent> pollKey() override {
        if (!queued_.empty()) {
            KeyEvent ev = queued_.front();
            queued_.pop_front();
            return ev;
        }
        if (gResized.exchange(false, std::memory_order_relaxed)) {
            return KeyEvent{KeyKind::Unknown, '\0'};
        }
        struct pollfd pfd{};
        pfd.fd = STDIN_FILENO;
        pfd.events = POLLIN;
        int ready = ::poll(&pfd, 1, 0);
        if (ready <= 0) return std::nullopt;
        char buf[64];
        ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
        if (n <= 0) return std::nullopt;
        for (ssize_t i = 0; i < n; ++i) parseByte(buf[i]);
        if (queued_.empty()) return std::nullopt;
        KeyEvent ev = queued_.front();
        queued_.pop_front();
        return ev;
    }

    std::pair<int, int> size() const override {
        struct winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
            return {static_cast<int>(ws.ws_col), static_cast<int>(ws.ws_row)};
        }
        return {80, 24};
    }

    void write(std::string_view text) override {
        if (text.empty()) return;
        std::fwrite(text.data(), 1, text.size(), stdout);
        std::fflush(stdout);
    }

    void bell() override { write("\a"); }

private:
    void restore() {
        if (!active_) return;
        write("\033[?25h\033[?1049l\033[0m");
        tcsetattr(STDIN_FILENO, TCSANOW, &orig_);
        sigaction(SIGWINCH, &origWinch_, nullptr);
        active_ = false;
    }

    enum class EscState { Ground, Esc, Csi };
    void parseByte(char ch) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (escState_ == EscState::Ground) {
            if (c == 0x1b) {
                escState_ = EscState::Esc;
            } else if (c == '\r' || c == '\n') {
                queued_.push_back({KeyKind::Enter, '\0'});
            } else if (c == 0x7f || c == 0x08) {
                queued_.push_back({KeyKind::Backspace, '\0'});
            } else if (c == '\t') {
                queued_.push_back({KeyKind::Tab, '\0'});
            } else if (c == 3) {
                queued_.push_back({KeyKind::CtrlC, '\0'});
            } else if (c >= 32 && c < 127) {
                char lc = static_cast<char>(c);
                if (lc >= 'A' && lc <= 'Z') lc = static_cast<char>(lc - 'A' + 'a');
                queued_.push_back({KeyKind::Char, lc});
            }
            return;
        }
        if (escState_ == EscState::Esc) {
            if (c == '[') {
                escState_ = EscState::Csi;
            } else {
                escState_ = EscState::Ground;
                if (c != 'O') queued_.push_back({KeyKind::Escape, '\0'});
                else escState_ = EscState::Esc;
                if (c == 'O') escState_ = EscState::Esc;
            }
            return;
        }
        // CSI: final byte 0x40..0x7e
        escState_ = EscState::Ground;
        switch (c) {
            case 'A': queued_.push_back({KeyKind::ArrowUp, '\0'}); break;
            case 'B': queued_.push_back({KeyKind::ArrowDown, '\0'}); break;
            case 'C': queued_.push_back({KeyKind::ArrowRight, '\0'}); break;
            case 'D': queued_.push_back({KeyKind::ArrowLeft, '\0'}); break;
            default: queued_.push_back({KeyKind::Unknown, '\0'}); break;
        }
    }

    struct termios orig_{};
    struct sigaction origWinch_{};
    bool active_ = false;
    EscState escState_ = EscState::Ground;
    std::deque<KeyEvent> queued_;
};
#endif

} // namespace

std::unique_ptr<Terminal> Terminal::create() {
#if defined(_WIN32)
    return std::make_unique<WindowsTerminal>();
#else
    return std::make_unique<PosixTerminal>();
#endif
}

} // namespace mr

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <conio.h>
  #include <windows.h>
#else
  #include <sys/ioctl.h>
  #include <termios.h>
  #include <unistd.h>
#endif

namespace {

constexpr int CTRL_KEY(int k) { return k & 0x1f; }

enum Key : int {
    KEY_NONE = 0,
    KEY_ENTER = 13,
    KEY_ESC = 27,
    KEY_BACKSPACE = 127,
    KEY_ARROW_LEFT = 1000,
    KEY_ARROW_RIGHT,
    KEY_ARROW_UP,
    KEY_ARROW_DOWN,
    KEY_DEL,
    KEY_HOME,
    KEY_END,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN
};

class Terminal {
public:
    Terminal() { enable_raw_mode(); }
    ~Terminal() { disable_raw_mode(); }

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    void enable_raw_mode() {
        if (raw_) return;
#ifdef _WIN32
        h_out_ = GetStdHandle(STD_OUTPUT_HANDLE);
        if (h_out_ != INVALID_HANDLE_VALUE && GetConsoleMode(h_out_, &orig_out_mode_)) {
            DWORD mode = orig_out_mode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(h_out_, mode);
        }
        h_in_ = GetStdHandle(STD_INPUT_HANDLE);
        if (h_in_ != INVALID_HANDLE_VALUE) {
            GetConsoleMode(h_in_, &orig_in_mode_);
        }
#else
        if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &orig_termios_) == 0) {
            struct termios raw = orig_termios_;
            raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
            raw.c_oflag &= ~(OPOST);
            raw.c_cflag |= (CS8);
            raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
            raw.c_cc[VMIN] = 0;
            raw.c_cc[VTIME] = 1; // 100ms timeout
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
        }
#endif
        raw_ = true;
    }

    void disable_raw_mode() {
        if (!raw_) return;
        // Restore screen state and show cursor
        write_raw("\x1b[2J\x1b[H\x1b[?25h");
#ifdef _WIN32
        if (h_out_ != INVALID_HANDLE_VALUE) {
            SetConsoleMode(h_out_, orig_out_mode_);
        }
        if (h_in_ != INVALID_HANDLE_VALUE) {
            SetConsoleMode(h_in_, orig_in_mode_);
        }
#else
        if (isatty(STDIN_FILENO)) {
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios_);
        }
#endif
        raw_ = false;
    }

    void get_window_size(int& rows, int& cols) const {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (h_out_ != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(h_out_, &csbi)) {
            cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
            rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
            return;
        }
#else
        struct winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
            rows = ws.ws_row;
            cols = ws.ws_col;
            return;
        }
#endif
        rows = 24;
        cols = 80;
    }

    int read_key() const {
#ifdef _WIN32
        int c = _getch();
        if (c == 0 || c == 224) {
            int ext = _getch();
            switch (ext) {
                case 72: return KEY_ARROW_UP;
                case 80: return KEY_ARROW_DOWN;
                case 75: return KEY_ARROW_LEFT;
                case 77: return KEY_ARROW_RIGHT;
                case 71: return KEY_HOME;
                case 79: return KEY_END;
                case 73: return KEY_PAGE_UP;
                case 81: return KEY_PAGE_DOWN;
                case 83: return KEY_DEL;
                default: return KEY_NONE;
            }
        }
        if (c == '\b') return KEY_BACKSPACE;
        if (c == '\r') return KEY_ENTER;
        return c;
#else
        char c = 0;
        ssize_t nread = 0;
        while ((nread = read(STDIN_FILENO, &c, 1)) != 1) {
            if (nread == -1) return KEY_NONE;
        }

        if (c == '\x1b') {
            char seq[3] = {0, 0, 0};
            if (read(STDIN_FILENO, &seq[0], 1) != 1) return KEY_ESC;
            if (read(STDIN_FILENO, &seq[1], 1) != 1) return KEY_ESC;

            if (seq[0] == '[') {
                if (seq[1] >= '0' && seq[1] <= '9') {
                    if (read(STDIN_FILENO, &seq[2], 1) != 1) return KEY_ESC;
                    if (seq[2] == '~') {
                        switch (seq[1]) {
                            case '1':
                            case '7': return KEY_HOME;
                            case '3': return KEY_DEL;
                            case '4':
                            case '8': return KEY_END;
                            case '5': return KEY_PAGE_UP;
                            case '6': return KEY_PAGE_DOWN;
                        }
                    }
                } else {
                    switch (seq[1]) {
                        case 'A': return KEY_ARROW_UP;
                        case 'B': return KEY_ARROW_DOWN;
                        case 'C': return KEY_ARROW_RIGHT;
                        case 'D': return KEY_ARROW_LEFT;
                        case 'H': return KEY_HOME;
                        case 'F': return KEY_END;
                    }
                }
            } else if (seq[0] == 'O') {
                switch (seq[1]) {
                    case 'H': return KEY_HOME;
                    case 'F': return KEY_END;
                }
            }
            return KEY_ESC;
        }
        if (c == '\b') return KEY_BACKSPACE;
        return static_cast<unsigned char>(c);
#endif
    }

    static void write_raw(const std::string& data) {
        std::fwrite(data.data(), 1, data.size(), stdout);
        std::fflush(stdout);
    }

private:
    bool raw_ = false;
#ifdef _WIN32
    HANDLE h_out_ = INVALID_HANDLE_VALUE;
    HANDLE h_in_ = INVALID_HANDLE_VALUE;
    DWORD orig_out_mode_ = 0;
    DWORD orig_in_mode_ = 0;
#else
    struct termios orig_termios_{};
#endif
};

class MiniEditor {
public:
    MiniEditor() {
        lines_.emplace_back("");
        set_status("HELP: Ctrl+S = Save | Ctrl+Q = Quit");
    }

    void open(const std::string& path) {
        filename_ = path;
        std::ifstream file(path);
        if (!file.is_open()) {
            set_status("New file: " + path);
            return;
        }
        lines_.clear();
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines_.push_back(std::move(line));
        }
        if (lines_.empty()) {
            lines_.emplace_back("");
        }
        dirty_ = false;
        set_status("Opened: " + path);
    }

    void run() {
        while (running_) {
            refresh_screen();
            process_keypress();
        }
    }

private:
    static constexpr int kQuitConfirmTimes = 2;

    Terminal term_;
    std::vector<std::string> lines_;
    std::string filename_;
    std::string status_msg_;
    std::chrono::steady_clock::time_point status_time_{};

    int cx_ = 0;
    int cy_ = 0;
    int row_off_ = 0;
    int col_off_ = 0;
    int screen_rows_ = 22;
    int screen_cols_ = 80;
    int quit_times_ = kQuitConfirmTimes;
    bool dirty_ = false;
    bool running_ = true;

    void set_status(const std::string& msg) {
        status_msg_ = msg;
        status_time_ = std::chrono::steady_clock::now();
    }

    void update_dimensions() {
        int total_rows = 24;
        int total_cols = 80;
        term_.get_window_size(total_rows, total_cols);
        screen_rows_ = std::max(1, total_rows - 2); // Reserve 2 lines for status + message bars
        screen_cols_ = std::max(1, total_cols);
    }

    void scroll() {
        if (cy_ < row_off_) row_off_ = cy_;
        if (cy_ >= row_off_ + screen_rows_) row_off_ = cy_ - screen_rows_ + 1;
        if (cx_ < col_off_) col_off_ = cx_;
        if (cx_ >= col_off_ + screen_cols_) col_off_ = cx_ - screen_cols_ + 1;
    }

    void refresh_screen() {
        update_dimensions();
        scroll();

        std::string buf;
        buf.reserve(4096);
        buf += "\x1b[?25l"; // Hide cursor
        buf += "\x1b[H";    // Move cursor to top-left

        for (int y = 0; y < screen_rows_; ++y) {
            int file_row = y + row_off_;
            if (file_row >= static_cast<int>(lines_.size())) {
                if (lines_.size() == 1 && lines_[0].empty() && y == screen_rows_ / 3) {
                    std::string welcome = "Mini C++ Console Editor";
                    if (static_cast<int>(welcome.size()) > screen_cols_) {
                        welcome.resize(screen_cols_);
                    }
                    int padding = (screen_cols_ - static_cast<int>(welcome.size())) / 2;
                    if (padding > 0) {
                        buf += '~';
                        buf.append(padding - 1, ' ');
                    }
                    buf += welcome;
                } else {
                    buf += '~';
                }
            } else {
                const std::string& line = lines_[file_row];
                if (col_off_ < static_cast<int>(line.size())) {
                    int len = std::min(static_cast<int>(line.size()) - col_off_, screen_cols_);
                    buf.append(line, col_off_, len);
                }
            }
            buf += "\x1b[K\r\n"; // Clear to end of line
        }

        // Status bar (inverted colors)
        buf += "\x1b[7m";
        std::string left = (filename_.empty() ? "[No Name]" : filename_) +
                           " - " + std::to_string(lines_.size()) + " lines" +
                           (dirty_ ? " (modified)" : "");
        std::string right = "Ln " + std::to_string(cy_ + 1) +
                            ", Col " + std::to_string(cx_ + 1);
        if (static_cast<int>(left.size()) > screen_cols_) {
            left.resize(screen_cols_);
        }
        buf += left;
        int len = static_cast<int>(left.size());
        while (len < screen_cols_) {
            if (screen_cols_ - len == static_cast<int>(right.size())) {
                buf += right;
                break;
            }
            buf += ' ';
            ++len;
        }
        buf += "\x1b[m\r\n";

        // Message bar
        buf += "\x1b[K";
        auto elapsed = std::chrono::steady_clock::now() - status_time_;
        if (!status_msg_.empty() && elapsed < std::chrono::seconds(5)) {
            int msg_len = std::min(static_cast<int>(status_msg_.size()), screen_cols_);
            buf.append(status_msg_, 0, msg_len);
        }

        // Place cursor
        int cursor_row = (cy_ - row_off_) + 1;
        int cursor_col = (cx_ - col_off_) + 1;
        buf += "\x1b[" + std::to_string(cursor_row) + ";" + std::to_string(cursor_col) + "H";
        buf += "\x1b[?25h"; // Show cursor

        Terminal::write_raw(buf);
    }

    std::string prompt(const std::string& label) {
        std::string input;
        while (true) {
            set_status(label + input);
            refresh_screen();

            int c = term_.read_key();
            if (c == KEY_NONE) continue;
            if (c == KEY_ESC) {
                set_status("");
                return "";
            }
            if (c == KEY_ENTER) {
                if (!input.empty()) {
                    set_status("");
                    return input;
                }
            } else if (c == KEY_BACKSPACE || c == CTRL_KEY('h')) {
                if (!input.empty()) input.pop_back();
            } else if (c >= 32 && c <= 126) {
                input.push_back(static_cast<char>(c));
            }
        }
    }

    void save() {
        if (filename_.empty()) {
            filename_ = prompt("Save as (ESC to cancel): ");
            if (filename_.empty()) {
                set_status("Save aborted.");
                return;
            }
        }

        std::ofstream file(filename_, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            set_status("Error: Could not save to " + filename_);
            return;
        }
        for (size_t i = 0; i < lines_.size(); ++i) {
            file << lines_[i];
            if (i + 1 < lines_.size()) file << '\n';
        }
        dirty_ = false;
        set_status("Saved: " + filename_);
    }

    void insert_char(char c) {
        lines_[cy_].insert(cx_, 1, c);
        ++cx_;
        dirty_ = true;
    }

    void insert_newline() {
        std::string& cur = lines_[cy_];
        std::string tail = cur.substr(cx_);
        cur.erase(cx_);
        lines_.insert(lines_.begin() + cy_ + 1, std::move(tail));
        ++cy_;
        cx_ = 0;
        dirty_ = true;
    }

    void delete_char_before() {
        if (cy_ == 0 && cx_ == 0) return;
        if (cx_ > 0) {
            lines_[cy_].erase(cx_ - 1, 1);
            --cx_;
        } else {
            cx_ = static_cast<int>(lines_[cy_ - 1].size());
            lines_[cy_ - 1] += lines_[cy_];
            lines_.erase(lines_.begin() + cy_);
            --cy_;
        }
        dirty_ = true;
    }

    void delete_char_at() {
        if (cx_ < static_cast<int>(lines_[cy_].size())) {
            lines_[cy_].erase(cx_, 1);
            dirty_ = true;
        } else if (cy_ + 1 < static_cast<int>(lines_.size())) {
            lines_[cy_] += lines_[cy_ + 1];
            lines_.erase(lines_.begin() + cy_ + 1);
            dirty_ = true;
        }
    }

    void move_cursor(int key) {
        switch (key) {
            case KEY_ARROW_LEFT:
                if (cx_ > 0) {
                    --cx_;
                } else if (cy_ > 0) {
                    --cy_;
                    cx_ = static_cast<int>(lines_[cy_].size());
                }
                break;
            case KEY_ARROW_RIGHT:
                if (cx_ < static_cast<int>(lines_[cy_].size())) {
                    ++cx_;
                } else if (cy_ + 1 < static_cast<int>(lines_.size())) {
                    ++cy_;
                    cx_ = 0;
                }
                break;
            case KEY_ARROW_UP:
                if (cy_ > 0) --cy_;
                break;
            case KEY_ARROW_DOWN:
                if (cy_ + 1 < static_cast<int>(lines_.size())) ++cy_;
                break;
            default:
                break;
        }
        int line_len = static_cast<int>(lines_[cy_].size());
        if (cx_ > line_len) cx_ = line_len;
    }

    void process_keypress() {
        int c = term_.read_key();
        if (c == KEY_NONE) return;

        switch (c) {
            case KEY_ENTER:
                insert_newline();
                break;
            case KEY_BACKSPACE:
            case CTRL_KEY('h'):
                delete_char_before();
                break;
            case KEY_DEL:
                delete_char_at();
                break;
            case KEY_HOME:
                cx_ = 0;
                break;
            case KEY_END:
                cx_ = static_cast<int>(lines_[cy_].size());
                break;
            case KEY_PAGE_UP:
            case KEY_PAGE_DOWN: {
                int dir = (c == KEY_PAGE_UP) ? KEY_ARROW_UP : KEY_ARROW_DOWN;
                for (int i = 0; i < screen_rows_; ++i) move_cursor(dir);
                break;
            }
            case KEY_ARROW_UP:
            case KEY_ARROW_DOWN:
            case KEY_ARROW_LEFT:
            case KEY_ARROW_RIGHT:
                move_cursor(c);
                break;
            case CTRL_KEY('s'):
                save();
                break;
            case CTRL_KEY('q'):
                if (dirty_ && quit_times_ > 1) {
                    set_status("Unsaved changes! Press Ctrl+Q again to quit.");
                    --quit_times_;
                    return;
                }
                running_ = false;
                break;
            case KEY_ESC:
            case CTRL_KEY('l'):
                break;
            case '\t':
                for (int i = 0; i < 4; ++i) insert_char(' ');
                break;
            default:
                if (c >= 32 && c <= 126) {
                    insert_char(static_cast<char>(c));
                }
                break;
        }
        quit_times_ = kQuitConfirmTimes;
    }
};

} // namespace

int main(int argc, char* argv[]) {
    if (argc >= 2 && (std::strcmp(argv[1], "-h") == 0 || std::strcmp(argv[1], "--help") == 0)) {
        std::cout << "Usage: " << argv[0] << " [filename]\n"
                  << "Keys:  Ctrl+S Save | Ctrl+Q Quit | Arrows/Home/End/PgUp/PgDn Move\n";
        return 0;
    }

    MiniEditor editor;
    if (argc >= 2) {
        editor.open(argv[1]);
    }
    editor.run();
    return 0;
}

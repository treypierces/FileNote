#include <iostream>
#include <sys/stat.h>
#include <chrono>
#include <filesystem>
#include <limits>
#include <system_error>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace fs = std::filesystem;

inline bool fileExists(const std::string& name) {
    struct stat buffer{};

    return stat(name.c_str(), &buffer) == 0;
}

std::string& getTarget() {
    using namespace std;

    static string target{};

    cout << "Enter path: ";
    getline(cin, target);

    if (!fileExists(target)) {
        cout << "Path does not exist, please enter a valid path." << endl;

        return getTarget();
    }

    return target;
}

void tryRemove(const std::string& path) {
    if (!fs::remove(path)) {
        throw fs::filesystem_error{
            "Unable to remove file because it does not exist",
            path,
            std::make_error_code(std::errc::no_such_file_or_directory)
        };
    }
}

void tryMove(const std::string& oldPath, const std::string& newPath) {
    fs::rename(oldPath, newPath);
}

bool readLineWithTimeout(std::string& line, const int timeoutSeconds) {
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(STDIN_FILENO, &readSet);

    timeval timeout{
        .tv_sec = timeoutSeconds,
        .tv_usec = 0
    };

    if (const int ready{select(STDIN_FILENO + 1, &readSet, nullptr, nullptr, &timeout)}; ready <= 0) {
        return false;
    }

    return static_cast<bool>(std::getline(std::cin, line));
}

class TerminalInputMode {
public:
    TerminalInputMode() : inputIsTerminal{isatty(STDIN_FILENO) != 0} {
        if (!inputIsTerminal) {
            return;
        }

        tcgetattr(STDIN_FILENO, &originalMode);

        termios inputMode{originalMode};
        inputMode.c_lflag &= ~(ICANON | ECHO);
        inputMode.c_cc[VMIN] = 0;
        inputMode.c_cc[VTIME] = 0;

        tcsetattr(STDIN_FILENO, TCSANOW, &inputMode);
    }

    ~TerminalInputMode() {
        if (inputIsTerminal) {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalMode);
        }
    }

private:
    bool inputIsTerminal{};
    termios originalMode{};
};

void printCountdownPrompt(const std::string& newPath, const int secondsRemaining) {
    std::cout << "\r\033[2KFile found. New path (" << secondsRemaining << " second"
              << (secondsRemaining != 1 ? "s" : "") << "): " << newPath << std::flush;
}

bool readCharacterWithTimeout(char& character, const int timeoutMilliseconds) {
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(STDIN_FILENO, &readSet);

    timeval timeout{
        .tv_sec = timeoutMilliseconds / 1000,
        .tv_usec = timeoutMilliseconds % 1000 * 1000
    };

    if (const int ready{select(STDIN_FILENO + 1, &readSet, nullptr, nullptr, &timeout)}; ready <= 0) {
        return false;
    }

    return read(STDIN_FILENO, &character, 1) == 1;
}

std::string getNewPathDuringCountdown() {
    using namespace std;

    string newPath{};

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    if (!isatty(STDIN_FILENO)) {
        cout << "File found. New path (40 seconds): " << flush;

        for (int i{40}; i > 0; --i) {
            if (readLineWithTimeout(newPath, 1)) {
                cout << endl;

                return newPath;
            }

            cout << "\rFile found. New path (" << i - 1 << " second" << (i != 2 ? "s" : "") << "): " << flush;
        }

        cout << endl;

        return {};
    }

    TerminalInputMode inputMode{};
    printCountdownPrompt(newPath, 40);

    const auto countdownStart{chrono::steady_clock::now()};
    int displayedSeconds{40};

    while (displayedSeconds > 0) {
        char character{};

        if (readCharacterWithTimeout(character, 100)) {
            do {
                if (character == '\n' || character == '\r') {
                    cout << endl;

                    return newPath;
                }

                if (character == 127 || character == '\b') {
                    if (!newPath.empty()) {
                        newPath.pop_back();
                        printCountdownPrompt(newPath, displayedSeconds);
                    }

                    continue;
                }

                newPath += character;
                printCountdownPrompt(newPath, displayedSeconds);
            } while (readCharacterWithTimeout(character, 0));
        }

        const auto elapsedSeconds{chrono::duration_cast<chrono::seconds>(chrono::steady_clock::now() - countdownStart).count()};
        const int secondsRemaining{40 - static_cast<int>(elapsedSeconds)};

        if (secondsRemaining != displayedSeconds) {
            displayedSeconds = secondsRemaining > 0 ? secondsRemaining : 0;
            printCountdownPrompt(newPath, displayedSeconds);
        }
    }

    cout << endl;

    return {};
}

int main() {
    using namespace std;

    cout << "\tFile Note\t" << endl << "-- How to use it --" << endl << "\t\tI\t\t" << endl;
    cout << "The file whose path is written in this CLI shall be deleted." << endl;
    cout << "The file will not be deleted unless it is not currently in use. Therefore, useful files will not be deleted." << endl;
    cout << "If the new path is written within 40 seconds of writing the original file path, it will be moved." << endl;
    cout << "If no new path is specified, the file will simply be deleted." << endl;
    cout << endl << endl;

    string path{getTarget()};
    const string newPath{getNewPathDuringCountdown()};

    try {
        if (!newPath.empty()) {
            tryMove(path, newPath);
            cout << "Successfully moved file to " << newPath << endl;
        } else {
            tryRemove(path);
            cout << "Successfully removed file at " << path << endl;
        }
    } catch (const fs::filesystem_error& e) {
        cout << "File operation failed: " << e.what() << endl;
        cout << " Error code: " << e.code().message() << endl;

        if (!e.path1().empty()) {
            cout << " Path 1: " << e.path1() << endl;
        }

        if (!e.path2().empty()) {
            cout << " Path 2: " << e.path2() << endl;
        }

        return 1;
    }

    return 0;
}

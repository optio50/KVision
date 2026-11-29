#ifndef DIAGNOSEPASS_H
#define DIAGNOSEPASS_H

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

// Where a diagnose tool may take the camera password. The command line is not one of them.
enum class DiagnosePasswordSource {
    Prompt,
    File,
    Refuse
};

struct DiagnoseLaunch {
    std::vector<std::string> positionals;
    std::string passwordFile;
    bool missingFilePath = false;
};

inline DiagnoseLaunch diagnoseParseArgs(int argc, char **argv)
{
    DiagnoseLaunch out;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i] ? argv[i] : "";
        if (arg == "--password-file") {
            if (i + 1 >= argc || !argv[i + 1]) {
                out.missingFilePath = true;
                return out;
            }
            out.passwordFile = argv[++i];
            continue;
        }
        out.positionals.push_back(arg);
    }
    return out;
}

inline bool diagnoseExtraPositional(int positionalCount, int expected)
{
    return positionalCount > expected;
}

// Owner can read it, and no group or other permission bit is set.
inline bool diagnosePasswordFileAllowed(unsigned mode)
{
    if ((mode & 077) != 0)
        return false;
    return (mode & 0400) != 0;
}

inline DiagnosePasswordSource diagnosePasswordSource(bool extraPositional, bool fileGiven, bool filePrivate, bool tty)
{
    if (extraPositional)
        return DiagnosePasswordSource::Refuse;
    if (fileGiven)
        return filePrivate ? DiagnosePasswordSource::File : DiagnosePasswordSource::Refuse;
    if (tty)
        return DiagnosePasswordSource::Prompt;
    return DiagnosePasswordSource::Refuse;
}

inline const char *diagnosePasswordError(DiagnosePasswordSource source, bool extraPositional, bool fileGiven,
                                         bool fileFound, bool emptyPassword)
{
    if (extraPositional)
        return "Do not pass the password on the command line. Run the command again without it.";
    if (source == DiagnosePasswordSource::Refuse && fileGiven && !fileFound)
        return "The password file cannot be read.";
    if (source == DiagnosePasswordSource::Refuse && fileGiven)
        return "The password file must be readable only by its owner.";
    if (source == DiagnosePasswordSource::Refuse)
        return "There is no terminal to prompt for the password. Pass --password-file with a file readable only by its owner.";
    if (emptyPassword)
        return "The password is empty.";
    return nullptr;
}

inline std::string diagnoseTrimLine(std::string line)
{
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    return line;
}

inline std::string diagnoseReadPasswordFromTerminal()
{
    termios oldt;
    if (tcgetattr(STDIN_FILENO, &oldt) != 0)
        return {};
    termios newt = oldt;
    newt.c_lflag &= ~ECHO;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &newt) != 0)
        return {};
    std::cerr << "Password: ";
    std::string line;
    std::getline(std::cin, line);
    std::cerr << "\n";
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    return diagnoseTrimLine(line);
}

inline std::string diagnoseReadPasswordFile(const std::string &path)
{
    struct stat st;
    if (stat(path.c_str(), &st) != 0)
        return {};
    if (!diagnosePasswordFileAllowed(st.st_mode))
        return {};
    std::ifstream in(path.c_str());
    if (!in)
        return {};
    std::string line;
    std::getline(in, line);
    return diagnoseTrimLine(line);
}

// Fills password. On failure error points at a static message and password is left empty.
inline bool diagnoseLoadPassword(const DiagnoseLaunch &launch, int expectedPositionals, std::string *password,
                                 const char **error)
{
    const bool extra = diagnoseExtraPositional(static_cast<int>(launch.positionals.size()), expectedPositionals);
    const bool fileGiven = !launch.passwordFile.empty();
    bool fileFound = false;
    bool filePrivate = false;
    if (fileGiven) {
        struct stat st;
        if (stat(launch.passwordFile.c_str(), &st) == 0) {
            fileFound = true;
            filePrivate = diagnosePasswordFileAllowed(st.st_mode);
        }
    }
    const bool tty = isatty(STDIN_FILENO) == 1;
    const DiagnosePasswordSource source = diagnosePasswordSource(extra, fileGiven, filePrivate, tty);
    std::string value;
    if (source == DiagnosePasswordSource::Prompt)
        value = diagnoseReadPasswordFromTerminal();
    else if (source == DiagnosePasswordSource::File)
        value = diagnoseReadPasswordFile(launch.passwordFile);
    const char *message = diagnosePasswordError(source, extra, fileGiven, fileFound, value.empty());
    if (message) {
        if (password)
            password->clear();
        if (error)
            *error = message;
        return false;
    }
    if (password)
        *password = value;
    if (error)
        *error = nullptr;
    return true;
}

#endif

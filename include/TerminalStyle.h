#ifndef TERMINAL_STYLE_H
#define TERMINAL_STYLE_H

#include <string>

namespace term {
    static const char* const Reset = "\033[0m";
    static const char* const Bold = "\033[1m";
    static const char* const Dim = "\033[2m";
    static const char* const Red = "\033[31m";
    static const char* const Green = "\033[32m";
    static const char* const Yellow = "\033[33m";
    static const char* const Blue = "\033[34m";
    static const char* const Magenta = "\033[35m";
    static const char* const Cyan = "\033[36m";

    inline std::string bold(const std::string& text) {
        return std::string(Bold) + text + Reset;
    }

    inline std::string color(const char* colorCode, const std::string& text) {
        return std::string(colorCode) + text + Reset;
    }

    inline std::string command(const std::string& text) {
        return std::string(Bold) + Cyan + text + Reset;
    }

    inline std::string item(const std::string& text) {
        return std::string(Bold) + Yellow + text + Reset;
    }

    inline std::string room(const std::string& text) {
        return std::string(Bold) + Green + text + Reset;
    }

    inline std::string warning(const std::string& text) {
        return std::string(Bold) + Red + text + Reset;
    }
}

#endif

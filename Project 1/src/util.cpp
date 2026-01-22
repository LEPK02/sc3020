#include "util.hpp"
#include <cctype>

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::vector<std::string> split_tokens(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        // skip separators
        while (i < line.size() && (std::isspace((unsigned char)line[i]) ||
                                   line[i] == ',' || line[i] == '\t')) {
            ++i;
        }
        if (i >= line.size()) break;

        // capture token
        size_t j = i;
        while (j < line.size() && !(std::isspace((unsigned char)line[j]) ||
                                    line[j] == ',' || line[j] == '\t')) {
            ++j;
        }
        out.emplace_back(line.substr(i, j - i));
        i = j;
    }
    return out;
}

#include "text.h"

#include <algorithm>

namespace nano_edr {
static char ToLower(char ch) {
    return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
}

static bool SameNoCase(char left, char right) {
    return ToLower(left) == ToLower(right);
}

bool EqualsIgnoreCase(const std::string& text, const std::string& value) {
    return std::ranges::equal(text, value, SameNoCase);
}

bool ContainsIgnoreCase(const std::string& text, const std::string& needle) {
    if (needle.empty())
        return true;

    return !std::ranges::search(text, needle, SameNoCase).empty();
}

bool EndsWithIgnoreCase(const std::string& text, const std::string& suffix) {
    if (suffix.size() > text.size())
        return false;

    return std::equal(suffix.rbegin(), suffix.rend(), text.rbegin(), SameNoCase);
}

}  // namespace nano_edr

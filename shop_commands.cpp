#include "shop_commands.hpp"

int toInt(const std::string& s) {
    std::size_t n = 0;
    long long v;
    try {
        v = std::stoll(s, &n);
    } catch (...) {
        throw std::invalid_argument("Ожидалось целое число: " + s);
    }
    if (n != s.size() || v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max())
        throw std::invalid_argument("Некорректное целое число: " + s);
    return static_cast<int>(v);
}

double toDouble(const std::string& s) {
    std::size_t n = 0;
    double v;
    try {
        v = std::stod(s, &n);
    } catch (...) {
        throw std::invalid_argument("Ожидалось число: " + s);
    }
    if (n != s.size() || !std::isfinite(v))
        throw std::invalid_argument("Некорректное число: " + s);
    return v;
}

Region parseRegion(const std::string& s) {
    if (s == "spb")
        return Region::Spb;
    else if (s == "moscow")
        return Region::Moscow;
    else if (s == "other")
        return Region::Other;
    throw std::invalid_argument("Регион: spb, moscow или other");
}

std::pair<int, int> parseRow(const std::string& s) {
    auto p = s.find(':');
    if (p == std::string::npos)
        throw std::invalid_argument("Позиция должна иметь вид id:qty");
    return {toInt(s.substr(0, p)), toInt(s.substr(p + 1))};
}

std::vector<std::string> tokenize(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> v;
    std::string x;
    while (in >> std::quoted(x)) {
        v.push_back(x);
    }
    return v;
}

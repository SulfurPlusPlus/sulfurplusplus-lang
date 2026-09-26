#include "semver.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <sstream>

namespace sulfur::semver {

namespace {

std::string sstrim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n\v");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n\v");
    return s.substr(a, b - a + 1);
}

bool isNumeric(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::vector<std::string> splitDots(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == '.') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

} // namespace

int compare(const Version& a, const Version& b) {
    if (a.major != b.major) return (a.major < b.major) ? -1 : 1;
    if (a.minor != b.minor) return (a.minor < b.minor) ? -1 : 1;
    if (a.patch != b.patch) return (a.patch < b.patch) ? -1 : 1;

    const bool aPreEmpty = a.prerelease.empty();
    const bool bPreEmpty = b.prerelease.empty();
    if (aPreEmpty && bPreEmpty) return 0;
    // A version without a prerelease has higher precedence than one with.
    if (aPreEmpty) return 1;
    if (bPreEmpty) return -1;

    const auto ap = splitDots(a.prerelease);
    const auto bp = splitDots(b.prerelease);
    const size_t n = std::min(ap.size(), bp.size());
    for (size_t i = 0; i < n; ++i) {
        const bool an = isNumeric(ap[i]);
        const bool bn = isNumeric(bp[i]);
        if (an && bn) {
            long av = std::stol(ap[i]);
            long bv = std::stol(bp[i]);
            if (av != bv) return (av < bv) ? -1 : 1;
        } else if (an != bn) {
            // Numeric identifiers always have lower precedence than alphanumeric.
            return an ? -1 : 1;
        } else {
            if (ap[i] != bp[i]) return (ap[i] < bp[i]) ? -1 : 1;
        }
    }
    if (ap.size() != bp.size()) return (ap.size() < bp.size()) ? -1 : 1;
    return 0;
}

bool Version::operator<(const Version& other) const  { return compare(*this, other) < 0; }
bool Version::operator==(const Version& other) const { return compare(*this, other) == 0; }
bool Version::operator!=(const Version& other) const { return compare(*this, other) != 0; }
bool Version::operator<=(const Version& other) const { return compare(*this, other) <= 0; }
bool Version::operator>(const Version& other) const  { return compare(*this, other) > 0; }
bool Version::operator>=(const Version& other) const { return compare(*this, other) >= 0; }

std::string Version::toString() const {
    std::ostringstream out;
    out << major << "." << minor << "." << patch;
    if (!prerelease.empty()) out << "-" << prerelease;
    if (!build.empty()) out << "+" << build;
    return out.str();
}

namespace {

// Parse the numeric core MAJOR[.MINOR[.PATCH]] starting at pos.
bool parseNumber(const std::string& s, size_t& pos, int& out) {
    std::string num;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        num += s[pos++];
    }
    if (num.empty()) return false;
    try {
        out = std::stoi(num);
    } catch (...) {
        return false;
    }
    return true;
}

} // namespace

std::optional<Version> Version::parse(const std::string& input) {
    std::string s = sstrim(input);
    if (s.empty()) return std::nullopt;

    size_t i = 0;
    if (s[i] == 'v' || s[i] == 'V') i++;
    if (i < s.size() && s[i] == '=') i++;

    Version v;
    if (!parseNumber(s, i, v.major)) return std::nullopt;
    if (i < s.size() && s[i] == '.') {
        i++;
        if (!parseNumber(s, i, v.minor)) return std::nullopt;
    }
    if (i < s.size() && s[i] == '.') {
        i++;
        if (!parseNumber(s, i, v.patch)) return std::nullopt;
    }

    if (i < s.size() && s[i] == '-') {
        size_t start = i + 1;
        v.prerelease = s.substr(start);
        size_t plus = v.prerelease.find('+');
        if (plus != std::string::npos) v.prerelease = v.prerelease.substr(0, plus);
        i = start + v.prerelease.size();
    }
    if (i < s.size() && s[i] == '+') {
        v.build = s.substr(i + 1);
        i++;
    }
    (void)i;
    return v;
}

namespace {

Version bumpMajor(const Version& v) { return Version{v.major + 1, 0, 0, v.prerelease, v.build}; }
Version bumpMinor(const Version& v) { return Version{v.major, v.minor + 1, 0, v.prerelease, v.build}; }
Version bumpPatch(const Version& v) { return Version{v.major, v.minor, v.patch + 1, v.prerelease, v.build}; }

} // namespace

bool Requirement::matches(const Version& v) const {
    switch (kind) {
        case Kind::Any:
            return true;
        case Kind::Exact:
            return compare(v, version) == 0;
        case Kind::Gt:
            return compare(v, version) > 0;
        case Kind::Gte:
            return compare(v, version) >= 0;
        case Kind::Lt:
            return compare(v, version) < 0;
        case Kind::Lte:
            return compare(v, version) <= 0;
        case Kind::Range:
            return compare(v, version) >= 0 && compare(v, upperBound) < 0;
        case Kind::Caret:
        case Kind::Tilde:
        case Kind::Wildcard:
            return compare(v, version) >= 0 && compare(v, upperBound) < 0;
    }
    return false;
}

std::optional<Requirement> Requirement::parse(const std::string& input) {
    std::string s = sstrim(input);
    if (s.empty() || s == "*" || s == "x" || s == "X") {
        Requirement r;
        r.kind = Kind::Any;
        return r;
    }

    Requirement r;

    const auto detectWildcard = [&]() -> bool {
        const auto star = s.find('*');
        const auto bigx = s.find('X');
        const auto lowx = s.find('x');
        size_t pos = std::string::npos;
        if (star != std::string::npos) pos = star;
        if (bigx != std::string::npos && (pos == std::string::npos || bigx < pos)) pos = bigx;
        if (lowx != std::string::npos && (pos == std::string::npos || lowx < pos)) pos = lowx;
        if (pos == std::string::npos) return false;

        r.kind = Kind::Wildcard;
        // Count the numeric components preceding the wildcard marker to decide
        // which level is wild ("1.x" -> minor, "1.2.*" -> patch).
        auto comps = splitDots(s.substr(0, pos));
        std::vector<std::string> parts;
        for (auto& c : comps) {
            c = sstrim(c);
            if (!c.empty()) parts.push_back(c);
        }
        if (parts.empty()) {
            r.kind = Kind::Any; // "*" / "x" -> any
            return true;
        }
        std::string core;
        for (size_t i = 0; i < parts.size(); ++i) {
            if (i) core += ".";
            core += parts[i];
        }
        auto ver = Version::parse(core);
        if (!ver) return false;
        r.version = *ver;
        if (parts.size() == 1) {
            r.majorWildcard = true;
            r.minorWildcard = true;
            r.upperBound = bumpMajor(*ver);
        } else {
            r.minorWildcard = true;
            r.patchWildcard = true;
            r.upperBound = bumpMinor(*ver);
        }
        return true;
    };

    if (detectWildcard()) return r;

    // Comma-separated comparators (e.g. ">=1.0, <2.0") form a range.
    if (s.find(',') != std::string::npos) {
        r.kind = Kind::Range;
        r.version = Version{0, 0, 0};
        r.upperBound = Version{INT32_MAX, 0, 0};
        std::vector<std::string> parts = splitDots(s);
        // Re-split on commas (splitDots used on '.' above; redo with ',')
        std::vector<std::string> comps;
        {
            std::string cur;
            for (char c : s) {
                if (c == ',') { comps.push_back(cur); cur.clear(); }
                else cur += c;
            }
            if (!cur.empty()) comps.push_back(cur);
        }
        for (const std::string& part : comps) {
            std::string token = sstrim(part);
            std::string op;
            if (token.size() >= 2 && (token[0] == '>' || token[0] == '<' || token[0] == '=') &&
                token[1] == '=') {
                op = token.substr(0, 2);
                token = sstrim(token.substr(2));
            } else if (token.size() >= 1 && (token[0] == '>' || token[0] == '<' || token[0] == '=')) {
                op = token.substr(0, 1);
                token = sstrim(token.substr(1));
            }
            auto ver = Version::parse(token);
            if (!ver) return std::nullopt;
            if (op == ">=") {
                r.version = *ver; // lower bound, inclusive
            } else if (op == ">") {
                // exclusive lower: store as version but mark via exact-ish? Range is inclusive lower only.
                r.version = *ver;
            } else if (op == "<") {
                r.upperBound = *ver;
            } else if (op == "<=") {
                r.upperBound = *ver;
            } else {
                // bare token in a range treated as exact-ish lower
                r.version = *ver;
            }
        }
        return r;
    }

    // Single-comparator / bare version forms.
    const char* op = nullptr;
    size_t consumed = 0;
    if (s.size() >= 2 && s[0] == '=' && s[1] == '=') { op = "=="; consumed = 2; r.kind = Kind::Exact; }
    else if (s[0] == '=' && s.size() > 1) { op = "="; consumed = 1; r.kind = Kind::Exact; }
    else if (s.size() >= 2 && s[0] == '>' && s[1] == '=') { op = ">="; consumed = 2; r.kind = Kind::Gte; }
    else if (s[0] == '>') { op = ">"; consumed = 1; r.kind = Kind::Gt; }
    else if (s.size() >= 2 && s[0] == '<' && s[1] == '=') { op = "<="; consumed = 2; r.kind = Kind::Lte; }
    else if (s[0] == '<') { op = "<"; consumed = 1; r.kind = Kind::Lt; }
    else if (s[0] == '^') { op = "^"; consumed = 1; r.kind = Kind::Caret; }
    else if (s[0] == '~') { op = "~"; consumed = 1; r.kind = Kind::Tilde; }
    else {
        r.kind = Kind::Caret; // bare version spec behaves as caret per manifest spec
    }

    (void)op;
    std::string verStr = sstrim(s.substr(consumed));
    auto ver = Version::parse(verStr);
    if (!ver) return std::nullopt;
    r.version = *ver;

    if (r.kind == Kind::Caret) {
        if (ver->major > 0) r.upperBound = bumpMajor(*ver);
        else if (ver->minor > 0) r.upperBound = bumpMinor(*ver);
        else r.upperBound = bumpPatch(*ver);
    } else if (r.kind == Kind::Tilde) {
        // Was a minor component specified? (i.e. the spec string contained a '.')
        if (verStr.find('.') != std::string::npos) {
            r.upperBound = bumpMinor(*ver);
        } else {
            r.upperBound = bumpMajor(*ver);
        }
    }
    return r;
}

} // namespace sulfur::semver

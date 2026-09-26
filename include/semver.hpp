#pragma once

#include <string>
#include <optional>
#include <vector>
#include <compare>

namespace sulfur::semver {

// A parsed semantic version: MAJOR.MINOR.PATCH[-prerelease][+build]
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;
    std::string prerelease;
    std::string build;

    bool operator<(const Version& other) const;
    bool operator==(const Version& other) const;
    bool operator!=(const Version& other) const;
    bool operator<=(const Version& other) const;
    bool operator>(const Version& other) const;
    bool operator>=(const Version& other) const;

    std::string toString() const;

    static std::optional<Version> parse(const std::string& s);
};

// A version requirement parsed from a requirement string.
struct Requirement {
    enum class Kind {
        Any,
        Exact,
        Caret,
        Tilde,
        Wildcard,
        Gt,
        Gte,
        Lt,
        Lte,
        Range
    };

    Kind kind = Kind::Any;
    Version version;
    Version upperBound;
    bool majorWildcard = false;
    bool minorWildcard = false;
    bool patchWildcard = false;

    bool matches(const Version& v) const;

    static std::optional<Requirement> parse(const std::string& s);
};

int compare(const Version& a, const Version& b);

} // namespace sulfur::semver
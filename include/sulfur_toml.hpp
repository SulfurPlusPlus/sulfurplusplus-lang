#pragma once

#include <string>
#include <vector>
#include <map>
#include <optional>

namespace sulfur::toml {

struct Dependency {
    std::string version;
    std::optional<std::string> git;
    std::optional<std::string> tag;
    std::optional<std::string> rev;
    std::optional<std::string> path;
    std::optional<std::string> registry;
    std::vector<std::string> features;
};

struct PackageInfo {
    std::string name;
    std::string version;
    std::string edition = "2026";
    std::string description;
    std::string license;
    std::vector<std::string> authors;
    std::string repository;
    std::string homepage;
};

struct BuildConfig {
    std::string entry = "src/main.sfpp";
    std::string target = "native";
    int opt_level = 0;
    bool unsafe = false;
};

struct ToolchainConfig {
    std::string sfpp;
};

struct FeatureList {
    std::map<std::string, std::vector<std::string>> features;
};

struct Profile {
    int opt_level = 0;
    bool lto = false;
};

struct ProfileConfig {
    std::map<std::string, Profile> profiles;
};

struct SulfurToml {
    PackageInfo package;
    std::map<std::string, Dependency> dependencies;
    std::map<std::string, Dependency> dev_dependencies;
    BuildConfig build;
    ToolchainConfig toolchain;
    FeatureList features;
    ProfileConfig profiles;
};

std::optional<SulfurToml> parse(const std::string& content);
std::optional<SulfurToml> parseFile(const std::string& path);
std::string render(const SulfurToml& toml);

} // namespace sulfur::toml

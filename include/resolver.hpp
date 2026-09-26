#pragma once

#include <string>
#include <vector>
#include <map>
#include <optional>
#include <filesystem>

#include "sulfur_toml.hpp"
#include "semver.hpp"

namespace sulfur::resolver {

namespace fs = std::filesystem;

// A resolved dependency entry ready to be installed
struct ResolvedDependency {
    std::string name;
    std::string source;  // "path", "git", or "registry"
    std::string version;  // resolved version (for registry deps)
    std::string localPath;  // local vendor path
    fs::path resolvedPath;  // where it was fetched/copied to
};

// Result of resolving all dependencies
struct ResolutionResult {
    std::vector<ResolvedDependency> dependencies;
    std::vector<ResolvedDependency> devDependencies;
    std::vector<std::string> errors;
    bool success = false;
};

// Resolve all dependencies from a parsed sulfur.toml
ResolutionResult resolve(const sulfur::toml::SulfurToml& toml, const fs::path& projectDir);

// Install resolved dependencies into a vendor/ directory
// Returns number of packages installed
int installResolved(const std::vector<ResolvedDependency>& deps,
                    const fs::path& projectDir,
                    const fs::path& vendorDir,
                    bool isDev);

// Update build configuration to include vendor/ directory
// Writes a sulfur.deps.toml or appends include paths to sulfur.toml
bool updateBuildConfig(const fs::path& projectDir,
                       const std::vector<ResolvedDependency>& deps,
                       const std::vector<ResolvedDependency>& devDeps);

} // namespace sulfur::resolver
#include "resolver.hpp"
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <set>
#include <algorithm>

namespace sulfur::resolver {

namespace fs = std::filesystem;

namespace {

fs::path cacheDir() {
    const char* home = std::getenv("HOME");
    if (!home) home = std::getenv("USERPROFILE");
    if (home) return fs::path(home) / ".sfpm" / "registry";
    return fs::current_path() / ".sfpm" / "registry";
}

// Maps a manifest dependency key (e.g. "asep_json") to the registry / vendor
// path form described in docs/PACKAGE_FORMAT.md ("@asep/json").
std::string pkgPath(const std::string& name) {
    const auto pos = name.find('_');
    if (pos != std::string::npos && pos > 0 && pos + 1 < name.size()) {
        return "@" + name.substr(0, pos) + "/" + name.substr(pos + 1);
    }
    return name;
}

// True if `child` is lexically contained within `parent` (avoids copying a
// directory into itself).
bool isInside(const fs::path& child, const fs::path& parent) {
    std::error_code ec;
    fs::path rel = fs::relative(child, parent, ec);
    if (ec || rel.empty()) return false;
    std::string r = rel.string();
    return r != "." && r.find("..") != 0;
}

// Resolved concrete version that a path dependency ships (from its own manifest).
struct VersionBinding {
    std::string version;
    fs::path manifestDir;
};

VersionBinding readPathVersion(const fs::path& src) {
    VersionBinding binding;
    fs::path manifest = src / "sulfur.toml";
    if (fs::exists(manifest)) {
        auto toml = sulfur::toml::parseFile(manifest.string());
        if (toml && !toml->package.version.empty()) {
            binding.version = toml->package.version;
        }
        binding.manifestDir = src;
    }
    return binding;
}

// Resolve a registry/git dependency from the local cache (~/.sfpm/registry).
// Returns the resolved version string and cache path, or empty strings if not
// cached.
struct CacheHit {
    std::string version;
    fs::path cachePath;
    bool found = false;
};

CacheHit lookupCache(const fs::path& regBase, const std::string& ppath,
                     const std::string& requirement, const std::string& fixedRef) {
    CacheHit hit;
    fs::path pkgCache = regBase / ppath;
    std::error_code ec;
    if (!fs::exists(pkgCache, ec)) return hit;

    if (!fixedRef.empty()) {
        // git dep pinned to a ref (tag/rev): cache dir is keyed by the ref.
        fs::path refCache = pkgCache / fixedRef;
        if (fs::exists(refCache)) {
            hit.version = fixedRef;
            hit.cachePath = refCache;
            hit.found = true;
        }
        return hit;
    }

    // Registry dep: enumerate cached version dirs and pick the highest that
    // satisfies the requirement.
    sulfur::semver::Requirement req;
    bool haveReq = false;
    if (!requirement.empty()) {
        auto rp = sulfur::semver::Requirement::parse(requirement);
        if (rp) { req = *rp; haveReq = true; }
    }

    std::optional<sulfur::semver::Version> best;
    std::string bestVer;
    for (auto& entry : fs::directory_iterator(pkgCache, ec)) {
        if (ec || !entry.is_directory(ec)) continue;
        std::string cand = entry.path().filename().string();
        auto vp = sulfur::semver::Version::parse(cand);
        if (!vp) continue;
        if (!haveReq || req.matches(*vp)) {
            if (!best || sulfur::semver::compare(*vp, *best) > 0) {
                best = *vp;
                bestVer = cand;
            }
        }
    }
    if (best) {
        hit.version = bestVer;
        hit.cachePath = pkgCache / bestVer;
        hit.found = true;
    }
    return hit;
}

} // namespace

// Version-conflict support ---------------------------------------------------

namespace {

struct Interval {
    std::optional<sulfur::semver::Version> lo;
    bool loInc = true;
    std::optional<sulfur::semver::Version> hi;
    bool hiInc = true;
};

Interval toInterval(const sulfur::semver::Requirement& r) {
    using K = sulfur::semver::Requirement::Kind;
    Interval iv;
    switch (r.kind) {
        case K::Any:
            return iv; // (-inf, +inf)
        case K::Exact:
            iv.lo = r.version; iv.loInc = true;
            iv.hi = r.version; iv.hiInc = true;
            return iv;
        case K::Gt:
            iv.lo = r.version; iv.loInc = false;
            return iv;
        case K::Gte:
            iv.lo = r.version; iv.loInc = true;
            return iv;
        case K::Lt:
            iv.hi = r.version; iv.hiInc = false;
            return iv;
        case K::Lte:
            iv.hi = r.version; iv.hiInc = true;
            return iv;
        case K::Range:
        case K::Caret:
        case K::Tilde:
        case K::Wildcard:
            iv.lo = r.version; iv.loInc = true;
            iv.hi = r.upperBound; iv.hiInc = false;
            return iv;
    }
    return iv;
}

bool requiresCompatible(const std::string& a, const std::string& b) {
    auto ra = sulfur::semver::Requirement::parse(a);
    auto rb = sulfur::semver::Requirement::parse(b);
    if (!ra || !rb) return true; // cannot parse → assume compatible (reported elsewhere)
    Interval ia = toInterval(*ra);
    Interval ib = toInterval(*rb);

    const auto& lt = [](const sulfur::semver::Version& x, const sulfur::semver::Version& y) {
        return sulfur::semver::compare(x, y) < 0;
    };
    const auto& le = [](const sulfur::semver::Version& x, const sulfur::semver::Version& y) {
        return sulfur::semver::compare(x, y) <= 0;
    };

    // Disjoint if 'a' lies entirely below 'b' or vice-versa.
    if (ia.hi && ib.lo) {
        int c = sulfur::semver::compare(*ia.hi, *ib.lo);
        if (c < 0) return false;
        if (c == 0 && (!ia.hiInc || !ib.loInc)) return false;
    }
    if (ib.hi && ia.lo) {
        int c = sulfur::semver::compare(*ib.hi, *ia.lo);
        if (c < 0) return false;
        if (c == 0 && (!ib.hiInc || !ia.loInc)) return false;
    }
    return true;
}

bool satisfies(const std::string& requirement, const std::string& version) {
    auto r = sulfur::semver::Requirement::parse(requirement);
    auto v = sulfur::semver::Version::parse(version);
    if (!r || !v) return true;
    return r->matches(*v);
}

} // namespace

// resolve ---------------------------------------------------------------------

ResolutionResult resolve(const sulfur::toml::SulfurToml& toml, const fs::path& projectDir) {
    ResolutionResult result;
    fs::path vendorBase = projectDir / "vendor";
    fs::path regBase = cacheDir();

    // name -> list of requirement strings (from version deps)
    std::map<std::string, std::vector<std::string>> reqSets;
    // name -> concrete version (from path deps)
    std::map<std::string, std::string> concrete;
    // absolute paths already visited (cycle guard for path deps)
    std::set<std::string> visited;

    auto resolveDep = [&](auto& self, const std::string& name,
                          const sulfur::toml::Dependency& dep,
                          bool dev) -> void {
        ResolvedDependency rd;
        rd.name = name;
        const std::string ppath = pkgPath(name);
        rd.resolvedPath = vendorBase / ppath;

        if (dep.path) {
            fs::path src = *dep.path;
            if (!src.is_absolute()) src = projectDir / src;
            std::error_code ec;
            if (!fs::exists(src, ec)) {
                result.errors.push_back("path dependency '" + name + "' not found: " + src.string());
                rd.source = "path"; rd.localPath = src.string();
            } else if (isInside(src, vendorBase)) {
                result.errors.push_back("path dependency '" + name + "' resolves inside vendor/ (" + src.string() + ")");
                rd.source = "path"; rd.localPath = src.string();
            } else {
                std::string absStr = src.string();
                if (visited.insert(absStr).second) {
                    VersionBinding vb = readPathVersion(src);
                    if (!vb.version.empty()) {
                        concrete[name] = vb.version;
                        rd.version = vb.version;
                    }
                    // Pull in transitive dependencies of the path dependency.
                    // A dependency's own dev-dependencies are NOT inherited by
                    // the consumer; only its regular dependencies are.
                    if (!vb.manifestDir.empty()) {
                        auto sub = sulfur::toml::parseFile((vb.manifestDir / "sulfur.toml").string());
                        if (sub) {
                            for (auto& [subName, subDep] : sub->dependencies)
                                self(self, subName, subDep, false);
                        }
                    }
                }
                rd.source = "path";
                rd.localPath = src.string();
                if (rd.version.empty())
                    result.errors.push_back("path dependency '" + name + "' has no version in its manifest");
            }
            if (dev) result.devDependencies.push_back(rd);
            else result.dependencies.push_back(rd);
            return;
        }

        if (dep.git) {
            rd.source = "git";
            std::string ref = dep.tag.value_or(dep.rev.value_or("main"));
            rd.version = ref;
            CacheHit hit = lookupCache(regBase, ppath, "", ref);
            if (hit.found) {
                rd.localPath = hit.cachePath.string();
            } else {
                rd.localPath = "";
                result.errors.push_back("git dependency '" + name + "' not cached locally (ref " + ref + ")");
            }
            if (dev) result.devDependencies.push_back(rd);
            else result.dependencies.push_back(rd);
            return;
        }

        if (!dep.version.empty()) {
            rd.source = "registry";
            reqSets[name].push_back(dep.version);
            CacheHit hit = lookupCache(regBase, ppath, dep.version, "");
            if (hit.found) {
                rd.version = hit.version;
                rd.localPath = hit.cachePath.string();
            } else {
                rd.localPath = "";
                // Not cached yet — record the requirement and let the install
                // step surface it. Do not fail hard so partial installs work.
                result.errors.push_back("registry dependency '" + name + "' version '" +
                                        dep.version + "' not found in local cache (" +
                                        regBase.string() + "/" + ppath + ")");
            }
            if (dev) result.devDependencies.push_back(rd);
            else result.dependencies.push_back(rd);
            return;
        }

        rd.source = "unknown";
        result.errors.push_back("dependency '" + name + "' has no resolution info (path/git/version/registry)");
        if (dev) result.devDependencies.push_back(rd);
        else result.dependencies.push_back(rd);
    };

    for (auto& [name, dep] : toml.dependencies)
        resolveDep(resolveDep, name, dep, false);
    for (auto& [name, dep] : toml.dev_dependencies)
        resolveDep(resolveDep, name, dep, true);

    // ---- Version conflict resolution ----
    // 1) concrete (path) versions must satisfy any requirements on the same name.
    for (auto& [name, reqs] : reqSets) {
        if (concrete.count(name)) {
            for (const auto& req : reqs) {
                if (!satisfies(req, concrete[name])) {
                    result.errors.push_back("version conflict for '" + name +
                                            "': path dependency is " + concrete[name] +
                                            " but requirement is " + req);
                }
            }
        }
    }
    // 2) multiple requirements on the same name must be mutually compatible.
    for (auto& [name, reqs] : reqSets) {
        for (size_t i = 0; i < reqs.size(); ++i)
            for (size_t j = i + 1; j < reqs.size(); ++j)
                if (!requiresCompatible(reqs[i], reqs[j]))
                    result.errors.push_back("version conflict for '" + name +
                                            "': requirements '" + reqs[i] +
                                            "' and '" + reqs[j] + "' are incompatible");
    }

    result.success = result.errors.empty();
    return result;
}

// installResolved -------------------------------------------------------------

int installResolved(const std::vector<ResolvedDependency>& deps,
                    const fs::path& projectDir,
                    const fs::path& vendorDir,
                    bool isDev) {
    (void)projectDir;
    int installed = 0;
    for (const auto& d : deps) {
        if (d.localPath.empty()) continue;
        fs::path src = d.localPath;
        fs::path dst = d.resolvedPath;
        if (src == dst) continue;
        if (fs::exists(dst)) {
            // Preserve the first resolved version for a given vendor path; a
            // conflicting later requirement is surfaced via the conflict
            // checks in resolve(), not by overwriting the vendored copy.
            std::cerr << "[sfpm install] " << d.name << ": already present at " << dst.string() << ", skipping\n";
            continue;
        }
        std::error_code ec;
        fs::create_directories(dst.parent_path(), ec);
        try {
            fs::remove_all(dst);
            if (fs::is_directory(src, ec)) {
                fs::copy(src, dst, fs::copy_options::recursive);
            } else if (fs::is_regular_file(src, ec)) {
                fs::copy_file(src, dst);
            } else {
                std::cerr << "[sfpm install] " << d.name << ": source path does not exist\n";
                continue;
            }
            ++installed;
            std::cout << "[sfpm install] " << d.name << " (" << d.source << ")"
                      << (isDev ? " [dev]" : "") << " -> " << dst.string() << "\n";
        } catch (const fs::filesystem_error& e) {
            std::cerr << "[sfpm install] " << d.name << ": " << e.what() << "\n";
        }
    }
    return installed;
}

// updateBuildConfig -----------------------------------------------------------

bool updateBuildConfig(const fs::path& projectDir,
                       const std::vector<ResolvedDependency>& deps,
                       const std::vector<ResolvedDependency>& devDeps) {
    std::ofstream out(projectDir / "sulfur.deps.toml");
    if (!out.is_open()) {
        std::cerr << "[sfpm] Could not write sulfur.deps.toml\n";
        return false;
    }
    out << "# Auto-generated by sfpm -- do not edit.\n"
        << "# Records the resolved dependency graph and vendor include paths.\n";
    out << "\n[vendor]\n";
    out << "dir = \"vendor\"\n";
    out << "\n[dependencies]\n";
    for (const auto& d : deps) {
        out << d.name << " = \"" << d.version << "\" # " << d.resolvedPath.string() << "\n";
    }
    out << "\n[dev-dependencies]\n";
    for (const auto& d : devDeps) {
        out << d.name << " = \"" << d.version << "\" # " << d.resolvedPath.string() << "\n";
    }
    out << "\n[imports]\n";
    for (const auto& d : deps) {
        if (d.source == "path" || d.source == "registry") {
            out << d.name << " = { path = \"" << d.resolvedPath.string() << "\" }\n";
        }
    }
    out.close();
    return true;
}

} // namespace sulfur::resolver

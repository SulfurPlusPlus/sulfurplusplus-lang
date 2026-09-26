#include "sulfur_toml.hpp"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace sulfur::toml {

namespace {

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string trimQuotes(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

std::vector<std::string> splitArray(const std::string& content) {
    std::vector<std::string> result;
    std::string s = trim(content);
    if (s.front() == '[' && s.back() == ']') {
        s = s.substr(1, s.size() - 2);
    }
    if (s.empty()) return result;

    std::string current;
    bool in_quotes = false;
    int bracket_depth = 0;
    for (char c : s) {
        if (c == '"') {
            in_quotes = !in_quotes;
            current += c;
        } else if (c == '[' && !in_quotes) {
            bracket_depth++;
            current += c;
        } else if (c == ']' && !in_quotes) {
            bracket_depth--;
            current += c;
        } else if (c == ',' && !in_quotes && bracket_depth == 0) {
            std::string item = trim(current);
            if (!item.empty()) {
                result.push_back(trimQuotes(item));
            }
            current.clear();
        } else {
            current += c;
        }
    }
    std::string item = trim(current);
    if (!item.empty()) {
        result.push_back(trimQuotes(item));
    }
    return result;
}

std::map<std::string, std::string> parseInlineTable(const std::string& content) {
    std::map<std::string, std::string> result;
    std::string s = trim(content);
    if (s.front() == '{' && s.back() == '}') {
        s = s.substr(1, s.size() - 2);
    }
    if (s.empty()) return result;

    std::vector<std::pair<std::string, std::string>> pairs;
    std::string key;
    std::string val;
    bool collecting_key = true;
    bool in_quotes = false;
    int bracket_depth = 0;

    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == '[' && !in_quotes) {
            bracket_depth++;
        } else if (c == ']' && !in_quotes) {
            bracket_depth--;
        }

        if (collecting_key) {
            if (!in_quotes && c == '=') {
                key = trim(key);
                collecting_key = false;
                val.clear();
            } else {
                key += c;
            }
        } else {
            if (c == ',' && !in_quotes && bracket_depth == 0) {
                pairs.push_back({trim(key), trim(val)});
                key.clear();
                val.clear();
                collecting_key = true;
            } else {
                val += c;
            }
        }
    }
    if (!key.empty()) {
        pairs.push_back({trim(key), trim(val)});
    }

    for (auto& [k, v] : pairs) {
        result[trimQuotes(k)] = trimQuotes(v);
    }
    return result;
}

struct KV {
    std::string key;
    std::string value;
};

struct Section {
    std::string name;
    std::vector<KV> kvs;
};

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> result;
    std::string current;
    for (char c : s) {
        if (c == delim) {
            result.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty()) result.push_back(current);
    return result;
}

std::vector<Section> parseSections(const std::string& content) {
    std::vector<Section> sections;
    Section* current = nullptr;
    std::istringstream stream(content);
    std::string line;

    while (std::getline(stream, line)) {
        std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed.substr(0, 1) == "#" || trimmed.substr(0, 2) == "//") {
            continue;
        }
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            std::string secName = trim(trimmed.substr(1, trimmed.size() - 2));
            sections.push_back({secName, {}});
            current = &sections.back();
        } else if (current && trimmed.find('=') != std::string::npos) {
            size_t eq_pos = trimmed.find('=');
            std::string key = trim(trimmed.substr(0, eq_pos));
            std::string value = trim(trimmed.substr(eq_pos + 1));
            current->kvs.push_back({key, value});
        }
    }
    return sections;
}

} // namespace

std::optional<SulfurToml> parseFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return std::nullopt;
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    return parse(content);
}

std::optional<SulfurToml> parse(const std::string& content) {
    SulfurToml result;
    auto sections = parseSections(content);

    for (auto& section : sections) {
        if (section.name == "package") {
            for (auto& kv : section.kvs) {
                if (kv.key == "name") result.package.name = trimQuotes(kv.value);
                else if (kv.key == "version") result.package.version = trimQuotes(kv.value);
                else if (kv.key == "edition") result.package.edition = trimQuotes(kv.value);
                else if (kv.key == "description") result.package.description = trimQuotes(kv.value);
                else if (kv.key == "license") result.package.license = trimQuotes(kv.value);
                else if (kv.key == "repository") result.package.repository = trimQuotes(kv.value);
                else if (kv.key == "homepage") result.package.homepage = trimQuotes(kv.value);
                else if (kv.key == "authors") {
                    result.package.authors = splitArray(kv.value);
                }
            }
        } else if (section.name == "dependencies") {
            for (auto& kv : section.kvs) {
                Dependency dep;
                std::string raw = kv.value;
                if (raw.front() == '{' && raw.back() == '}') {
                    auto fields = parseInlineTable(raw);
                    if (fields.count("version")) dep.version = fields["version"];
                    if (fields.count("git")) dep.git = fields["git"];
                    if (fields.count("tag")) dep.tag = fields["tag"];
                    if (fields.count("rev")) dep.rev = fields["rev"];
                    if (fields.count("path")) dep.path = fields["path"];
                    if (fields.count("registry")) dep.registry = fields["registry"];
                    if (fields.count("features")) {
                        dep.features = splitArray(fields["features"]);
                    }
                } else {
                    dep.version = trimQuotes(raw);
                }
                result.dependencies[kv.key] = dep;
            }
        } else if (section.name == "dev-dependencies") {
            for (auto& kv : section.kvs) {
                Dependency dep;
                std::string raw = kv.value;
                if (raw.front() == '{' && raw.back() == '}') {
                    auto fields = parseInlineTable(raw);
                    if (fields.count("version")) dep.version = fields["version"];
                    if (fields.count("git")) dep.git = fields["git"];
                    if (fields.count("tag")) dep.tag = fields["tag"];
                    if (fields.count("rev")) dep.rev = fields["rev"];
                    if (fields.count("path")) dep.path = fields["path"];
                    if (fields.count("registry")) dep.registry = fields["registry"];
                    if (fields.count("features")) {
                        dep.features = splitArray(fields["features"]);
                    }
                } else {
                    dep.version = trimQuotes(raw);
                }
                result.dev_dependencies[kv.key] = dep;
            }
        } else if (section.name == "build") {
            for (auto& kv : section.kvs) {
                if (kv.key == "entry") result.build.entry = trimQuotes(kv.value);
                else if (kv.key == "target") result.build.target = trimQuotes(kv.value);
                else if (kv.key == "opt-level") {
                    try { result.build.opt_level = std::stoi(kv.value); } catch (...) {}
                }
                else if (kv.key == "unsafe") {
                    result.build.unsafe = (kv.value == "true" || kv.value == "false") ? (kv.value == "true") : false;
                }
            }
        } else if (section.name == "toolchain") {
            for (auto& kv : section.kvs) {
                if (kv.key == "sfpp") result.toolchain.sfpp = trimQuotes(kv.value);
            }
        } else if (section.name == "features") {
            for (auto& kv : section.kvs) {
                std::string raw = kv.value;
                if (raw.front() == '{' && raw.back() == '}') {
                    auto fields = parseInlineTable(raw);
                    if (fields.count("default")) {
                        result.features.features[kv.key] = splitArray(fields["default"]);
                    } else if (fields.count("features")) {
                        result.features.features[kv.key] = splitArray(fields["features"]);
                    }
                } else {
                    result.features.features[kv.key] = splitArray(raw);
                }
            }
        } else if (section.name.substr(0, 8) == "profile.") {
            std::string profileName = section.name.substr(8);
            Profile profile;
            for (auto& kv : section.kvs) {
                if (kv.key == "opt-level") {
                    try { profile.opt_level = std::stoi(kv.value); } catch (...) {}
                }
                else if (kv.key == "lto") {
                    profile.lto = (kv.value == "true" || kv.value == "false") ? (kv.value == "true") : false;
                }
            }
            result.profiles.profiles[profileName] = profile;
        }
    }

    return result;
}

std::string render(const SulfurToml& toml) {
    std::ostringstream out;

    out << "[package]\n";
    if (!toml.package.name.empty()) out << "name = \"" << toml.package.name << "\"\n";
    if (!toml.package.version.empty()) out << "version = \"" << toml.package.version << "\"\n";
    if (!toml.package.edition.empty()) out << "edition = \"" << toml.package.edition << "\"\n";
    if (!toml.package.description.empty()) out << "description = \"" << toml.package.description << "\"\n";
    if (!toml.package.license.empty()) out << "license = \"" << toml.package.license << "\"\n";
    if (!toml.package.repository.empty()) out << "repository = \"" << toml.package.repository << "\"\n";
    if (!toml.package.homepage.empty()) out << "homepage = \"" << toml.package.homepage << "\"\n";
    if (!toml.package.authors.empty()) {
        out << "authors = [";
        for (size_t i = 0; i < toml.package.authors.size(); ++i) {
            if (i > 0) out << ", ";
            out << "\"" << toml.package.authors[i] << "\"";
        }
        out << "]\n";
    }

    if (!toml.dependencies.empty()) {
        out << "\n[dependencies]\n";
        for (auto& [name, dep] : toml.dependencies) {
            bool hasExtras = dep.git.has_value() || dep.tag.has_value() || dep.rev.has_value() ||
                             dep.path.has_value() || dep.registry.has_value() || !dep.features.empty();
            if (!dep.version.empty() && !hasExtras) {
                out << name << " = \"" << dep.version << "\"\n";
            } else {
                out << name << " = {";
                bool first = true;
                if (!dep.version.empty()) { out << "version = \"" << dep.version << "\""; first = false; }
                if (dep.git.has_value()) { if (!first) out << ", "; out << "git = \"" << *dep.git << "\""; first = false; }
                if (dep.tag.has_value()) { if (!first) out << ", "; out << "tag = \"" << *dep.tag << "\""; first = false; }
                if (dep.rev.has_value()) { if (!first) out << ", "; out << "rev = \"" << *dep.rev << "\""; first = false; }
                if (dep.path.has_value()) { if (!first) out << ", "; out << "path = \"" << *dep.path << "\""; first = false; }
                if (dep.registry.has_value()) { if (!first) out << ", "; out << "registry = \"" << *dep.registry << "\""; first = false; }
                if (!dep.features.empty()) {
                    if (!first) out << ", ";
                    out << "features = [";
                    for (size_t i = 0; i < dep.features.size(); ++i) {
                        if (i > 0) out << ", ";
                        out << "\"" << dep.features[i] << "\"";
                    }
                    out << "]";
                }
                out << "}\n";
            }
        }
    }

    if (!toml.dev_dependencies.empty()) {
        out << "\n[dev-dependencies]\n";
        for (auto& [name, dep] : toml.dev_dependencies) {
            bool hasExtras = dep.git.has_value() || dep.tag.has_value() || dep.rev.has_value() ||
                             dep.path.has_value() || dep.registry.has_value() || !dep.features.empty();
            if (!dep.version.empty() && !hasExtras) {
                out << name << " = \"" << dep.version << "\"\n";
            } else {
                out << name << " = {";
                bool first = true;
                if (!dep.version.empty()) { out << "version = \"" << dep.version << "\""; first = false; }
                if (dep.git.has_value()) { if (!first) out << ", "; out << "git = \"" << *dep.git << "\""; first = false; }
                if (dep.tag.has_value()) { if (!first) out << ", "; out << "tag = \"" << *dep.tag << "\""; first = false; }
                if (dep.rev.has_value()) { if (!first) out << ", "; out << "rev = \"" << *dep.rev << "\""; first = false; }
                if (dep.path.has_value()) { if (!first) out << ", "; out << "path = \"" << *dep.path << "\""; first = false; }
                if (dep.registry.has_value()) { if (!first) out << ", "; out << "registry = \"" << *dep.registry << "\""; first = false; }
                if (!dep.features.empty()) {
                    if (!first) out << ", ";
                    out << "features = [";
                    for (size_t i = 0; i < dep.features.size(); ++i) {
                        if (i > 0) out << ", ";
                        out << "\"" << dep.features[i] << "\"";
                    }
                    out << "]";
                }
                out << "}\n";
            }
        }
    }

    if (!toml.features.features.empty()) {
        out << "\n[features]\n";
        for (auto& [name, feats] : toml.features.features) {
            out << name << " = [";
            for (size_t i = 0; i < feats.size(); ++i) {
                if (i > 0) out << ", ";
                out << "\"" << feats[i] << "\"";
            }
            out << "]\n";
        }
    }

    if (toml.build.target != "native" || toml.build.opt_level != 0 || toml.build.unsafe) {
        out << "\n[build]\n";
        if (toml.build.entry != "src/main.sfpp") out << "entry = \"" << toml.build.entry << "\"\n";
        if (toml.build.target != "native") out << "target = \"" << toml.build.target << "\"\n";
        if (toml.build.opt_level != 0) out << "opt-level = " << toml.build.opt_level << "\n";
        if (toml.build.unsafe) out << "unsafe = true\n";
    }

    if (!toml.toolchain.sfpp.empty()) {
        out << "\n[toolchain]\n";
        out << "sfpp = \"" << toml.toolchain.sfpp << "\"\n";
    }

    for (auto& [name, profile] : toml.profiles.profiles) {
        out << "\n[profile." << name << "]\n";
        if (profile.opt_level != 0) out << "opt-level = " << profile.opt_level << "\n";
        if (profile.lto) out << "lto = true\n";
    }

    return out.str();
}

} // namespace sulfur::toml

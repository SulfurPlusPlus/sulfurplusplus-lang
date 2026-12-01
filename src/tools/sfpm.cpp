#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
#include <cstdlib>
#include "../include/version.hpp"
#include "../include/sulfur_toml.hpp"
#include "../include/resolver.hpp"

namespace fs = std::filesystem;

#include "../include/formatter.hpp"
#include "../include/linter.hpp"
#include "../include/lexer.hpp"
#include "../include/parser.hpp"

static void printHelp() {
    std::cout << "Sulfur++ Package Manager & Dev Toolchain (sfpm) v" << __SULFUR_VERSION__ << "\n"
              << "Usage: sfpm <command> [options]\n\n"
              << "Commands:\n"
              << "  init <project_name>   Initialize a new Sulfur++ project\n"
              << "  run [file.sfpp]       Run project entry point or script\n"
              << "  test                  Run automated project tests\n"
              << "  bench                 Run performance benchmark suite\n"
              << "  fmt [file/dir]        Format Sulfur++ source files\n"
              << "  lint [file/dir]       Run static analysis and code linter\n"
              << "  install [package]     Install dependencies or a specific package\n"
              << "  build [options]       Build project standalone executable\n"
              << "  version               Show sfpm and language version\n"
              << "  help                  Show this help message\n";
}

static int formatFile(const fs::path& p) {
    std::ifstream in(p);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    Formatter fmt(4);
    std::string formatted = fmt.formatSource(content, p.string());
    if (formatted != content && !formatted.empty()) {
        std::ofstream out(p);
        out << formatted << "\n";
        out.close();
        std::cout << "[fmt] Formatted: " << p.string() << "\n";
    }
    return 0;
}

static int runFmt(const std::string& target) {
    if (!target.empty() && fs::is_regular_file(target)) {
        return formatFile(target);
    }
    std::vector<std::string> dirs = {"src", "tests", "examples"};
    for (const auto& d : dirs) {
        if (fs::exists(d) && fs::is_directory(d)) {
            for (const auto& entry : fs::recursive_directory_iterator(d)) {
                auto ext = entry.path().extension();
                if (ext == ".sfpp" || ext == ".spp") {
                    formatFile(entry.path());
                }
            }
        }
    }
    std::cout << "[fmt] Formatting complete.\n";
    return 0;
}

static int lintFile(const fs::path& p) {
    std::ifstream in(p);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    try {
        Lexer lexer(content, p.string());
        auto tokens = lexer.tokenize();
        Parser parser(std::move(tokens));
        auto stmts = parser.parse();

        Linter linter;
        auto issues = linter.lint(stmts, p.string());
        for (const auto& issue : issues) {
            std::cout << issue.filename << ":" << issue.line << ":" << issue.col
                      << ": \033[33mwarning [" << issue.rule << "]\033[0m: "
                      << issue.message << "\n"
                      << "  hint: " << issue.hint << "\n";
        }
        return (int)issues.size();
    } catch (...) {
        return 0;
    }
}

static int runLint(const std::string& target) {
    int totalIssues = 0;
    if (!target.empty() && fs::is_regular_file(target)) {
        totalIssues += lintFile(target);
    } else {
        std::vector<std::string> dirs = {"src", "tests", "examples"};
        for (const auto& d : dirs) {
            if (fs::exists(d) && fs::is_directory(d)) {
                for (const auto& entry : fs::recursive_directory_iterator(d)) {
                    if (entry.path().extension() == ".sfpp") {
                        totalIssues += lintFile(entry.path());
                    }
                }
            }
        }
    }
    std::cout << "[lint] Linter finished with " << totalIssues << " issue(s).\n";
    return 0;
}

static std::string g_argv0;

// std::system returns a wait status on POSIX (e.g. 256 for exit code 1).
// Normalise it so main() never truncates a failure into success.
static int systemStatus(int status) {
    return status == 0 ? 0 : 1;
}

static std::string getSfppCmd() {
    if (!g_argv0.empty()) {
        try {
            fs::path binDir = fs::path(g_argv0).parent_path();
            if (!binDir.empty()) {
                if (fs::exists(binDir / "sfpp.exe")) return (binDir / "sfpp.exe").string();
                if (fs::exists(binDir / "sfpp")) return (binDir / "sfpp").string();
            }
        } catch (...) {}
    }
    if (fs::exists("build/sfpp")) return "./build/sfpp";
    if (fs::exists("build/sfpp.exe")) return "build\\sfpp.exe";
    if (fs::exists("./sfpp")) return "./sfpp";
    if (fs::exists("sfpp.exe")) return "sfpp.exe";
    if (fs::exists("sfpp.cmd")) return "sfpp.cmd";
#ifdef _WIN32
    return "sfpp.cmd";
#else
    return "sfpp";
#endif
}

static int runBench() {
    if (fs::exists("benchmarks/run_benchmarks.sfpp")) {
        std::string cmd = getSfppCmd() + " benchmarks/run_benchmarks.sfpp";
        return systemStatus(std::system(cmd.c_str()));
    }
    std::cerr << "[sfpm] Benchmark script not found.\n";
    return 1;
}

static int initProject(const std::string& name) {
    fs::path projDir = name.empty() ? fs::current_path() : fs::current_path() / name;
    if (!name.empty()) {
        fs::create_directories(projDir);
    }

    fs::path pkgFile = projDir / "sulfur.toml";
    if (fs::exists(pkgFile)) {
        std::cerr << "[sfpm] Project already initialized: sulfur.toml exists.\n";
        return 1;
    }

    std::string projName = name.empty() ? projDir.filename().string() : name;

    // Create sulfur.toml
    std::ofstream pkg(pkgFile);
    pkg << "# Sulfur++ Project Manifest\n"
        << "# See https://docs.sulfur.dev/package-format for full reference.\n"
        << "\n"
        << "[package]\n"
        << "name = \"" << projName << "\"\n"
        << "version = \"0.1.0\"\n"
        << "edition = \"2026\"\n"
        << "description = \"A Sulfur++ project\"\n"
        << "license = \"MIT\"\n"
        << "\n"
        << "[dependencies]\n"
        << "\n"
        << "[dev-dependencies]\n"
        << "\n"
        << "[features]\n"
        << "default = []\n"
        << "\n"
        << "[build]\n"
        << "entry = \"src/main.sfpp\"\n"
        << "target = \"native\"\n"
        << "opt-level = 0\n"
        << "\n"
        << "[toolchain]\n"
        << "sfpp = \"2.0.0\"\n";
    pkg.close();

    // Create src/main.sfpp
    fs::create_directories(projDir / "src");
    std::ofstream mainFile(projDir / "src" / "main.sfpp");
    mainFile << "import std/io as io;\n\n"
              << "seq main() {\n"
              << "    io.Terminal.Out(\"Hello from " << projName << "!\\n\");\n"
              << "}\n\n"
              << "main();\n";
    mainFile.close();

    // Create tests directory
    fs::create_directories(projDir / "tests");
    std::ofstream testFile(projDir / "tests" / "test_basic.sfpp");
    testFile << "import std/io as io;\n\n"
              << "seq assert(cond, name) {\n"
              << "    if (!cond) throw \"Test failed: \" + name;\n"
              << "    io.Terminal.Out(\"PASS: \" + name + \"\\n\");\n"
              << "}\n\n"
              << "assert(1 + 1 == 2, \"Basic arithmetic\");\n";
    testFile.close();

    std::ofstream gitignoreFile(projDir / ".gitignore");
    gitignoreFile << "# Build artifacts\n"
                     << "/build/\n"
                     << "*.exe\n"
                     << "*.o\n"
                     << "\n"
                     << "# IDE\n"
                     << ".vscode/\n"
                     << ".idea/\n";
    gitignoreFile.close();

    std::ofstream sfppJsonFile(projDir / ".sfpp.json");
    sfppJsonFile << "{\n"
                    << "  \"name\": \"" << projName << "\",\n"
                    << "  \"version\": \"0.1.0\",\n"
                    << "  \"entry\": \"src/main.sfpp\",\n"
                    << "  \"target\": \"native\",\n"
                    << "  \"opt-level\": 0\n"
                    << "}\n";
    sfppJsonFile.close();

    std::cout << "[sfpm] Successfully initialized Sulfur++ project: " << projName << "\n"
              << "       Manifest: sulfur.toml\n"
              << "       Entry point: src/main.sfpp\n"
              << "       To run: sfpm run\n";
    return 0;
}

static int runProject(const std::string& target) {
    std::string script = target;
    if (script.empty()) {
        if (fs::exists("sulfur.toml")) {
            script = "src/main.sfpp";
        } else if (fs::exists("sfpm.json")) {
            script = "src/main.sfpp";
        } else if (fs::exists("main.sfpp")) {
            script = "main.sfpp";
        } else if (fs::exists("src/main.spp")) {
            script = "src/main.spp";
        } else if (fs::exists("main.spp")) {
            script = "main.spp";
        } else {
            std::cerr << "[sfpm] No entry script specified and sulfur.toml/sfpm.json not found.\n";
            return 1;
        }
    }

    std::string cmd = getSfppCmd() + " " + script;
    return systemStatus(std::system(cmd.c_str()));
}

static int testProject() {
#ifdef _WIN32
    if (fs::exists("run_tests.cmd")) {
        return systemStatus(std::system("run_tests.cmd"));
    }
#endif
    std::cout << "[sfpm] Running tests in tests/ ...\n";
    int passed = 0, failed = 0;
    for (const auto& entry : fs::directory_iterator("tests")) {
        auto ext = entry.path().extension();
        if (ext == ".sfpp" || ext == ".spp") {
            std::string file = entry.path().string();
            std::string cmd = getSfppCmd() + " \"" + file + "\"";
            int res = std::system(cmd.c_str());
            if (res == 0) passed++;
            else failed++;
        }
    }
    std::cout << "\n[sfpm] Results: " << passed << " passed, " << failed << " failed.\n";
    return (failed == 0) ? 0 : 1;
}

static int resolveDeps(const sulfur::toml::SulfurToml& toml) {
    fs::path projectDir = fs::current_path();
    std::cout << "[sfpm] Resolving dependencies from sulfur.toml...\n";

    auto result = sulfur::resolver::resolve(toml, projectDir);

    for (const auto& d : result.dependencies) {
        std::cout << "[sfpm] resolved " << d.name << " (" << d.source << ")\n";
        if (!d.version.empty()) std::cout << "        version: " << d.version << "\n";
        std::cout << "        into:   " << d.resolvedPath.string() << "\n";
    }
    for (const auto& d : result.devDependencies) {
        std::cout << "[sfpm] resolved " << d.name << " (" << d.source << ") [dev]\n";
        if (!d.version.empty()) std::cout << "        version: " << d.version << "\n";
        std::cout << "        into:   " << d.resolvedPath.string() << "\n";
    }

    if (!result.errors.empty()) {
        std::cerr << "\n[sfpm] Dependency resolution encountered " << result.errors.size()
                  << " issue(s):\n";
        for (const auto& e : result.errors)
            std::cerr << "  - " << e << "\n";
    }

    fs::path vendorDir = projectDir / "vendor";
    int installed =
        sulfur::resolver::installResolved(result.dependencies, projectDir, vendorDir, false) +
        sulfur::resolver::installResolved(result.devDependencies, projectDir, vendorDir, true);
    sulfur::resolver::updateBuildConfig(projectDir, result.dependencies, result.devDependencies);

    std::cout << "[sfpm] Installed " << installed << " package(s) into "
              << vendorDir.string() << "/\n";
    std::cout << "[sfpm] Wrote sulfur.deps.toml\n";
    return result.success ? 0 : 1;
}

static int buildProject() {
    fs::path tomlPath = "sulfur.toml";
    if (!fs::exists(tomlPath)) {
        std::cerr << "[sfpm] No sulfur.toml found. Run 'sfpm init' first.\n";
        return 1;
    }

    auto tomlOpt = sulfur::toml::parseFile(tomlPath.string());
    if (!tomlOpt.has_value()) {
        std::cerr << "[sfpm] Failed to parse sulfur.toml\n";
        return 1;
    }

    const auto& toml = tomlOpt.value();
    std::string projName = toml.package.name.empty() ? "app" : toml.package.name;
    std::string entry = toml.build.entry.empty() ? "src/main.sfpp" : toml.build.entry;
    std::string out = projName;

    std::cout << "[sfpm] Building project: " << projName << "\n";
    if (!toml.package.version.empty()) {
        std::cout << "[sfpm] Version: " << toml.package.version << "\n";
    }
    std::cout << "[sfpm] Entry point: " << entry << "\n";
    std::cout << "[sfpm] Target: " << toml.build.target << "\n";
    if (toml.build.opt_level > 0) {
        std::cout << "[sfpm] Optimization level: " << toml.build.opt_level << "\n";
    }

    // Resolve dependencies before building.
    if (!toml.dependencies.empty() || !toml.dev_dependencies.empty()) {
        std::cout << "[sfpm] Resolving build dependencies...\n";
        if (resolveDeps(toml) != 0) {
            std::cerr << "[sfpm] Dependency resolution failed; aborting build.\n";
            return 1;
        }
    }

    std::string cmdStr = getSfppCmd() + " --compile " + entry + " -o " + out;
    if (toml.build.opt_level > 0) {
        cmdStr += " -O" + std::to_string(toml.build.opt_level);
    }

    std::cout << "[sfpm] Running: " << cmdStr << "\n";
    int result = std::system(cmdStr.c_str());
    if (result == 0) {
        std::cout << "[sfpm] Build successful: " << out << "\n";
    } else {
        std::cerr << "[sfpm] Build failed (exit code " << result << ")\n";
    }
    return systemStatus(result);
}

int main(int argc, char* argv[]) {
    if (argc > 0 && argv[0]) {
        g_argv0 = argv[0];
    }
    if (argc < 2) {
        printHelp();
        return 0;
    }

    std::string cmd = argv[1];
    if (cmd == "help" || cmd == "--help" || cmd == "-h") {
        printHelp();
        return 0;
    }
    if (cmd == "version" || cmd == "--version" || cmd == "-v") {
        std::cout << "sfpm version " << __SULFUR_VERSION__ << " (Sulfur++ Language Package Manager)\n";
        return 0;
    }
    if (cmd == "init") {
        std::string name = (argc >= 3) ? argv[2] : "";
        return initProject(name);
    }
    if (cmd == "run") {
        std::string target = (argc >= 3) ? argv[2] : "";
        return runProject(target);
    }
    if (cmd == "test") {
        return testProject();
    }
    if (cmd == "bench") {
        return runBench();
    }
    if (cmd == "fmt") {
        std::string target = (argc >= 3) ? argv[2] : "";
        return runFmt(target);
    }
    if (cmd == "lint") {
        std::string target = (argc >= 3) ? argv[2] : "";
        return runLint(target);
    }
    if (cmd == "install") {
        fs::path tomlPath = "sulfur.toml";
        if (!fs::exists(tomlPath)) {
            std::cout << "[sfpm] No sulfur.toml found, nothing to install.\n";
            return 0;
        }
        auto tomlOpt = sulfur::toml::parseFile(tomlPath.string());
        if (!tomlOpt.has_value()) {
            std::cerr << "[sfpm] Failed to parse sulfur.toml\n";
            return 1;
        }
        auto toml = tomlOpt.value();
        std::string pkgArg = (argc >= 3) ? argv[2] : "";
        if (!pkgArg.empty()) {
            bool found = toml.dependencies.count(pkgArg) || toml.dev_dependencies.count(pkgArg);
            if (!found) {
                std::cerr << "[sfpm] Package '" << pkgArg << "' not found in sulfur.toml\n";
                return 1;
            }
            // Resolve only the requested package (and whatever it needs).
            sulfur::toml::SulfurToml filtered;
            filtered.package = toml.package;
            filtered.build = toml.build;
            if (toml.dependencies.count(pkgArg))
                filtered.dependencies[pkgArg] = toml.dependencies.at(pkgArg);
            if (toml.dev_dependencies.count(pkgArg))
                filtered.dev_dependencies[pkgArg] = toml.dev_dependencies.at(pkgArg);
            std::cout << "[sfpm] Resolving single package: " << pkgArg << "\n";
            return resolveDeps(filtered);
        }
        return resolveDeps(toml);
    }
    if (cmd == "build") {
        return buildProject();
    }

    std::cerr << "[sfpm] Unknown command: " << cmd << "\n"
              << "Run 'sfpm help' for available commands.\n";
    return 1;
}

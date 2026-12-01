#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <chrono>
#include <thread>
#include <filesystem>
#include <cstdlib>
#include <cctype>
#include "../include/lexer.hpp"
#include "../include/parser.hpp"
#include "../include/resolver.hpp"
#include "../include/semantic/analyzer.hpp"
#include "../include/version.hpp"
#include "../include/interpreter.hpp"
#include "../include/error.hpp"
#include "../include/compiler.hpp"
#include "../include/diagnostic.hpp"
#include "../include/ir/ast_lower.hpp"
#include "../include/ir/passes.hpp"
#include <iomanip>
#include <csignal>

static std::string formatDuration(double ms) {
    double us = ms * 1000.0;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    if (ms >= 86400000.0) {
        oss << (ms / 86400000.0) << " d (" << us << " us)";
    } else if (ms >= 3600000.0) {
        oss << (ms / 3600000.0) << " h (" << us << " us)";
    } else if (ms >= 60000.0) {
        oss << (ms / 60000.0) << " m (" << us << " us)";
    } else if (ms >= 1000.0) {
        oss << (ms / 1000.0) << " s (" << us << " us)";
    } else if (ms >= 1.0) {
        oss << ms << " ms (" << us << " us)";
    } else {
        oss << us << " us";
    }
    return oss.str();
}

static std::string readFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw IOError("Cannot open file: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void printErrorContext(const std::string& filename, int errorLine, const std::string& colorCode = "\033[31;1m") {
    if (errorLine <= 0 || filename == "<repl>") return;
    try {
        std::ifstream f(filename);
        if (!f) return;
        std::string line;
        std::vector<std::string> lines;
        while (std::getline(f, line)) {
            lines.push_back(line);
        }
        
        int startLine = std::max(1, errorLine - 5);
        int endLine = std::min((int)lines.size(), errorLine + 2);

        std::cerr << "\n";
        for (int i = startLine; i <= endLine; i++) {
            if (i == errorLine) {
                std::cerr << "\033[36m" << std::setw(4) << i << " |\033[0m " << colorCode << lines[i - 1] << "\033[0m\n";
                size_t firstNonSpace = lines[i - 1].find_first_not_of(" \t");
                if (firstNonSpace == std::string::npos) firstNonSpace = 0;
                std::cerr << "       " << colorCode << std::string(firstNonSpace, ' ') << "^-- Here\033[0m\n";
            } else {
                std::cerr << "\033[36m" << std::setw(4) << i << " |\033[0m " << lines[i - 1] << "\n";
            }
        }
        std::cerr << "\n";
    } catch (...) {}
}

static void printBanner() {
    std::cerr
        << "+-----------------------------------+\n"
        << "|  sfpp - Sulfur++ Runtime      |\n"
        << "+-----------------------------------+\n";
}

static void runREPL(bool debug, bool jit) {
    printBanner();
    std::cerr << "Type 'exit' or Ctrl+C to quit.\n\n";
    Interpreter interp(debug, jit);
    if (debug) {
        std::cerr << "[DEBUG] Initializing Sulfur++ Debug Mode...\n"
                  << "[DEBUG]   File Path: <repl>\n"
                  << "[DEBUG]   Active Flags: --debug\n"
                  << "[DEBUG]   Sulfur++ Version: " << __SULFUR_VERSION__ << "\n"
                  << "[DEBUG]   Combust Version:  " << __COMBUST_VERSION__ << "\n"
                  << "[DEBUG] --------------------------------------------------\n";
    }

    interp.injectBuiltinsIntoGlobal();

    std::string line;
    std::string buffer;
    int parenDepth = 0;
    int braceDepth = 0;
    int bracketDepth = 0;

    // Count bracket nesting while ignoring string/char literals and // comments,
    // so input such as Terminal.Out("(") does not look like an unfinished line.
    auto scanLine = [](const std::string& text, int& parens, int& braces, int& brackets) {
        bool inString = false, inChar = false;
        for (size_t i = 0; i < text.size(); ++i) {
            char c = text[i];
            if (inString) {
                if (c == '\\' && i + 1 < text.size()) ++i;
                else if (c == '"') inString = false;
                continue;
            }
            if (inChar) {
                if (c == '\\' && i + 1 < text.size()) ++i;
                else if (c == '\'') inChar = false;
                continue;
            }
            if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') break;
            if (c == '"') { inString = true; continue; }
            if (c == '\'') { inChar = true; continue; }
            if (c == '(') ++parens;
            else if (c == ')') --parens;
            else if (c == '{') ++braces;
            else if (c == '}') --braces;
            else if (c == '[') ++brackets;
            else if (c == ']') --brackets;
        }
    };

    auto parseSource = [](const std::string& src) {
        Lexer lex(src, "<repl>");
        auto tokens = lex.tokenize();
        Parser par(std::move(tokens));
        return par.parse();
    };

    while (true) {
        std::string prompt = (parenDepth > 0 || braceDepth > 0 || bracketDepth > 0) ? "... " : "sfpp> ";
        std::cerr << "\n" << prompt;
        if (!std::getline(std::cin, line)) break;

        if (line == "exit" || line == "quit") break;

        if (buffer.empty() && line.empty()) continue;

        buffer += line + "\n";

        scanLine(line, parenDepth, braceDepth, bracketDepth);

        // Continue reading if brackets are unmatched
        if (parenDepth > 0 || braceDepth > 0 || bracketDepth > 0) {
            continue;
        }

        // Reset depth counters
        parenDepth = braceDepth = bracketDepth = 0;

        try {
            auto start = std::chrono::high_resolution_clock::now();
            std::vector<StmtPtr> stmts;
            try {
                stmts = parseSource(buffer);
            } catch (SulfurError&) {
                // REPL convenience: a line ending without ';' is retried with one
                // appended, so interactive input does not require semicolons.
                std::string trimmed = buffer;
                while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back())))
                    trimmed.pop_back();
                if (trimmed.empty() || trimmed.back() == ';')
                    throw;
                stmts = parseSource(trimmed + ";");
            }

            if (stmts.empty()) {
                buffer.clear();
                continue;
            }

            // For REPL: evaluate all but the last statement normally
            // For the last statement, if it's an expression, print its result
            for (size_t i = 0; i < stmts.size(); ++i) {
                if (i == stmts.size() - 1) {
                    // Check if last statement is an expression statement
                    if (auto *es = std::get_if<ExprStmt>(&stmts[i]->data)) {
                        ValuePtr result = interp.evalREPLExpr(*es->expr);
                        if (!result->isNull()) {
                            std::cerr << "\n\033[90m=> \033[0m" << result->toString() << "\n";
                        }
                    } else {
                        std::vector<StmtPtr> singleStmt;
                        singleStmt.push_back(std::move(stmts[i]));
                        interp.run(singleStmt, "<repl>");
                    }
                } else {
                    std::vector<StmtPtr> singleStmt;
                    singleStmt.push_back(std::move(stmts[i]));
                    interp.run(singleStmt, "<repl>");
                }
            }

            if (debug) {
                auto end = std::chrono::high_resolution_clock::now();
                double duration = std::chrono::duration<double, std::milli>(end - start).count();
                std::cerr << "\n[DEBUG] Execution finished in " << formatDuration(duration) << "\n";
            }
        } catch (SulfurError& e) {
            std::string colorCode = "\033[31;1m";
            if (e.code.rfind("FE_", 0) == 0) colorCode = "\033[35;1m";
            else if (e.code.rfind("W_", 0) == 0) colorCode = "\033[33;1m";

            std::cerr << colorCode << "[" << e.code << "]";
            if (e.line > 0) std::cerr << " line " << e.line;
            std::cerr << ": " << e.what() << "\033[0m\n";
            if (!e.hint.empty()) std::cerr << "  \033[33mhint: " << e.hint << "\033[0m\n";
        } catch (std::exception& e) {
            std::cerr << "\033[31;1mError: " << e.what() << "\033[0m\n";
        }

        buffer.clear();
    }
}

static int runInit(const std::string& name) {
    std::string defaultName = name.empty() ? "sulfur_project" : name;
    try {
        Interpreter interp(false, false);
        interp.injectBuiltinsIntoGlobal();

        if (!defaultName.empty()) {
            interp.registerVirtualFile("/emulated/sfpp/init-name", defaultName);
        }

        auto script = interp.readVirtualFile("/emulated/sfpp/run-init.sfpp");
        if (!script.has_value()) {
            std::cerr << "\033[31;1mError: Embedded init script not found.\033[0m\n";
            return 1;
        }

        Lexer lex(*script, "/emulated/sfpp/run-init.sfpp");
        auto tokens = lex.tokenize();
        Parser par(std::move(tokens));
        auto stmts = par.parse();

        SemanticAnalyzer sem;
        sem.analyze(stmts, "/emulated/sfpp/run-init.sfpp");
        for (const auto& d : sem.getDiagnostics()) {
            DiagnosticEngine::render(d, std::cerr, true);
        }

        interp.run(stmts, "/emulated/sfpp/run-init.sfpp");

        auto readVfs = [&](const std::string& path) -> std::string {
            auto content = interp.readVirtualFile(path);
            if (!content.has_value()) {
                throw std::runtime_error("Init script did not produce virtual config: " + path);
            }
            return *content;
        };

        std::string projName = readVfs("/emulated/sfpp/init-name");
        std::string projDir = readVfs("/emulated/sfpp/init-dir");
        std::string target = readVfs("/emulated/sfpp/init-target");
        std::string flashStr = readVfs("/emulated/sfpp/init-flash");
        std::string optStr = readVfs("/emulated/sfpp/init-opt");
        std::string gitStr = readVfs("/emulated/sfpp/init-git");

        bool initGit = (gitStr == "true");
        bool enableFlash = (flashStr == "true");
        int optLevel = 0;
        try { optLevel = std::stoi(optStr); } catch (...) {}

        if (projDir.empty()) projDir = "./" + projName;

        std::filesystem::path projPath(projDir);
        std::filesystem::create_directories(projPath);
        std::filesystem::path pkgFile = projPath / "sulfur.toml";
        if (std::filesystem::exists(pkgFile)) {
            std::cerr << "[sfpp] Project already initialized: sulfur.toml exists.\n";
            return 1;
        }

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
            << "target = \"" << target << "\"\n"
            << "opt-level = " << optLevel << "\n"
            << (enableFlash ? "unsafe = true\n" : "")
            << "\n"
            << "[toolchain]\n"
            << "sfpp = \"2.0.0\"\n";
        pkg.close();

        std::filesystem::create_directories(projPath / "src");
        std::ofstream mainFile(projPath / "src" / "main.sfpp");
        mainFile << "import std/io as io;\n\n"
                 << "seq main() {\n"
                 << "    io.Terminal.Out(\"Hello from " << projName << "!\\n\");\n"
                 << "}\n\n"
                 << "main();\n";
        mainFile.close();

        std::filesystem::create_directories(projPath / "tests");
        std::ofstream testFile(projPath / "tests" / "test_basic.sfpp");
        testFile << "import std/io as io;\n\n"
                 << "seq assert(cond, name) {\n"
                 << "    if (!cond) throw \"Test failed: \" + name;\n"
                 << "    io.Terminal.Out(\"PASS: \" + name + \"\\n\");\n"
                 << "}\n\n"
                 << "assert(1 + 1 == 2, \"Basic arithmetic\");\n";
        testFile.close();

        std::ofstream gitignoreFile(projPath / ".gitignore");
        gitignoreFile << "# Build artifacts\n"
                         << "/build/\n"
                         << "*.exe\n"
                         << "*.o\n"
                         << "\n"
                         << "# IDE\n"
                         << ".vscode/\n"
                         << ".idea/\n";
        gitignoreFile.close();

        std::ofstream sfppJsonFile(projPath / ".sfpp.json");
        sfppJsonFile << "{\n"
                        << "  \"name\": \"" << projName << "\",\n"
                        << "  \"version\": \"0.1.0\",\n"
                        << "  \"entry\": \"src/main.sfpp\",\n"
                        << "  \"target\": \"" << target << "\",\n"
                        << "  \"opt-level\": " << optLevel << ",\n"
                        << "  \"unsafe\": " << (enableFlash ? "true" : "false") << ",\n"
                        << "  \"git\": " << (initGit ? "true" : "false") << "\n"
                        << "}\n";
        sfppJsonFile.close();

        if (initGit) {
            std::string gitInit = "git init \"" + projPath.string() + "\"";
            int rc = std::system(gitInit.c_str());
            if (rc != 0) {
                std::cerr << "[sfpp] Warning: git init failed.\n";
            }
        }

        std::cout << "[sfpp] Successfully initialized Sulfur++ project: " << projName << "\n"
                  << "       Manifest: " << pkgFile.u8string() << "\n"
                  << "       Entry point: src/main.sfpp\n"
                  << "       Target: " << target << "\n"
                  << "       Optimization: " << optLevel << "\n"
                  << (enableFlash ? "       Flash after build: enabled\n" : "")
                  << (initGit ? "       Git repository: initialized\n" : "")
                  << "       To run: sfpm run\n";
        return 0;
    } catch (std::exception& e) {
        std::cerr << "\033[31;1mError: " << e.what() << "\033[0m\n";
        return 1;
    }
}

static int runFile(const std::string& filename, bool debug, bool watch, bool jit) {
    auto runOnce = [&](const std::string& filename, bool debug, bool watch, bool jit) -> int {
        std::string absPath = filename;
        if (filename != "<repl>" && !filename.empty()) {
            try {
                absPath = std::filesystem::absolute(filename).string();
            } catch (...) {}
        }
        if (debug) {
            std::cerr << "[DEBUG] Initializing Sulfur++ Debug Mode...\n"
                      << "[DEBUG]   File Path: " << absPath << "\n"
                      << "[DEBUG]   Active Flags: --debug" << (watch ? ", --watch" : "") << (jit ? ", --jit" : "") << "\n"
                      << "[DEBUG]   Sulfur++ Version: " << __SULFUR_VERSION__ << "\n"
                      << "[DEBUG]   Combust Version:  " << __COMBUST_VERSION__ << "\n"
                      << "[DEBUG] --------------------------------------------------\n";
        }
        try {
            auto start = std::chrono::high_resolution_clock::now();
            std::string src = readFile(filename);
            Lexer lex(src, filename);
            auto tokens = lex.tokenize();
            Parser par(std::move(tokens));
            auto stmts = par.parse();

            SemanticAnalyzer sem;
            sem.analyze(stmts, filename);

            for (const auto& d : sem.getDiagnostics()) {
                DiagnosticEngine::render(d, std::cerr, true);
            }

            if (debug) {
                std::cerr << "\n[DEBUG] Symbol Table & Scope Hierarchy:\n" << sem.dumpSymbols() << "\n";
            }

            Interpreter interp(debug, jit);
            interp.injectBuiltinsIntoGlobal();
            interp.run(stmts, absPath);
            if (debug) {
                auto end = std::chrono::high_resolution_clock::now();
                double duration = std::chrono::duration<double, std::milli>(end - start).count();
                std::cerr << "\n[DEBUG] Execution finished in " << formatDuration(duration) << "\n";
            }
            return 0;
        } catch (SulfurError& e) {
            Diagnostic d{
                (e.code.rfind("FE_", 0) == 0) ? DiagnosticSeverity::FATAL :
                (e.code.rfind("W_", 0) == 0) ? DiagnosticSeverity::WARNING :
                DiagnosticSeverity::ERROR,
                e.code,
                e.what(),
                filename,
                e.line,
                e.col,
                1,
                e.hint
            };
            DiagnosticEngine::render(d, std::cerr, true);
            return 1;
        } catch (std::exception& e) {
            std::cerr << "\033[31;1mError: " << e.what() << "\033[0m\n";
            return 1;
        }
    };

    if (!watch) return runOnce(filename, debug, watch, jit);

    std::cerr << "[combust] Watching " << filename << " ...\n";
    auto lastWrite = std::filesystem::last_write_time(filename);
    runOnce(filename, debug, watch, jit);
    while (true) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        try {
            auto cur = std::filesystem::last_write_time(filename);
            if (cur != lastWrite) {
                lastWrite = cur;
                std::cerr << "\n[combust] File changed - reloading...\n";
                runOnce(filename, debug, watch, jit);
            }
        } catch (...) {}
    }
    return 0;
}

int main(int argc, char* argv[]) {
    std::signal(SIGINT, [](int sig) {
        std::cout << "\n[E_KEYBOARD_INT!] Whoops! Keyboard interrupt called!\n" << std::flush;
        std::_Exit(sig);
    });

    bool debug = false;
    bool watch = false;
    bool compile = false;
    bool jit = false;
    bool emitIr = false;
    bool repl = false;
    bool init = false;
    std::string filename;
    std::string outputPath;
    std::string initName;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--debug" || arg == "-d") debug = true;
        else if (arg == "--watch" || arg == "-w") watch = true;
        else if (arg == "--compile" || arg == "-c") compile = true;
        else if (arg == "--jit" || arg == "-j") jit = true;
        else if (arg == "--emit-ir") emitIr = true;
        else if (arg == "--repl") repl = true;
        else if (arg == "--init") init = true;
        else if (arg == "-o" && i + 1 < argc) {
            outputPath = argv[++i];
        }
        else if (arg == "--version" || arg == "-v") {
            std::cout << "sfpp " << __COMBUST_VERSION__ << " (Sulfur++ Runtime)\n";
            return 0;
        }
        else if (arg == "--help" || arg == "-h") {
            std::cout <<
                "sfpp - The Sulfur++ Execution Engine\n\n"
                "USAGE:\n"
                "    sfpp [OPTIONS] [FILE]\n\n"
                "DESCRIPTION:\n"
                "    Executes Sulfur++ scripts (.sfpp, .spp). If no file is provided, an interactive\n"
                "    REPL session is started.\n\n"
                "OPTIONS:\n"
                "    -d, --debug      Enable verbose debug tracing and memory tracking\n"
                "    -w, --watch      Start the runtime in watch mode (auto-reloads on save)\n"
                "    -c, --compile    Compile to a standalone native executable\n"
                "    -o <output>      Specify output file path (used with -c)\n"
                "    -j, --jit        Force Just-In-Time (JIT) compilation for all functions\n"
                "        --emit-ir    Emit Sulfur-IR (intermediate representation) and exit\n"
                "    -v, --version    Print version information\n"
                "    -h, --help       Print this help message\n"
                "    --repl           Start an interactive REPL session\n"
                "    --init [name]    Initialize a new Sulfur++ project using embedded prompts\n";
            return 0;
        }
        else if (arg[0] != '-') {
            if (init) {
                initName = arg;
            } else {
                filename = arg;
            }
        }
    }

    if (init) {
        return runInit(initName);
    }

    if (repl) {
        runREPL(debug, jit);
        return 0;
    }

    if (filename.empty() && !compile) {
        runREPL(debug, jit);
        return 0;
    }

    if (emitIr) {
        if (filename.empty()) {
            std::cerr << "\033[31;1mError: --emit-ir requires a source file.\033[0m\n";
            return 1;
        }
        try {
            std::string src = readFile(filename);
            Lexer lex(src, filename);
            auto tokens = lex.tokenize();
            Parser par(std::move(tokens));
            auto stmts = par.parse();

            ASTLowerer lowerer;
            auto irModule = lowerer.lower(stmts, filename);
            ir_passes::runAllPasses(irModule);
            std::cout << irModule.dump();
            return 0;
        } catch (SulfurError& e) {
            Diagnostic d{
                (e.code.rfind("FE_", 0) == 0) ? DiagnosticSeverity::FATAL :
                (e.code.rfind("W_", 0) == 0) ? DiagnosticSeverity::WARNING :
                DiagnosticSeverity::ERROR,
                e.code, e.what(), filename, e.line, e.col, 1, e.hint
            };
            DiagnosticEngine::render(d, std::cerr, true);
            return 1;
        } catch (std::exception& e) {
            std::cerr << "\033[31;1mError: " << e.what() << "\033[0m\n";
            return 1;
        }
    }

    if (compile) {
        if (filename.empty()) {
            std::cerr << "\033[31;1mError: --compile requires a source file.\033[0m\n";
            return 1;
        }
        return compileFile(filename, outputPath);
    }

    return runFile(filename, debug, watch, jit);
}

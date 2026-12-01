#include "compiler.hpp"
#include "error.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <vector>
#else
#include <unistd.h>
#endif

// Directory containing the running sfpp executable. Used so `--compile` works
// from any working directory when the toolchain layout is <root>/build/sfpp
// (headers in <root>/include, libsulfur next to the binary).
static std::filesystem::path executableDir() {
    try {
#ifdef _WIN32
        char buf[MAX_PATH];
        if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
            return std::filesystem::path(buf).parent_path();
        }
#elif defined(__APPLE__)
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::vector<char> buf(size + 1);
        if (_NSGetExecutablePath(buf.data(), &size) == 0) {
            return std::filesystem::weakly_canonical(buf.data()).parent_path();
        }
#else
        std::vector<char> buf(4096);
        ssize_t len = readlink("/proc/self/exe", buf.data(), buf.size() - 1);
        if (len > 0) {
            buf[len] = '\0';
            return std::filesystem::path(buf.data()).parent_path();
        }
#endif
    } catch (...) {}
    return {};
}

static std::filesystem::path resolveLayoutPath(const std::filesystem::path& cwdRelative,
                                               const std::filesystem::path& exeRelative) {
    if (std::filesystem::exists(cwdRelative)) {
        return std::filesystem::absolute(cwdRelative);
    }
    auto exeDir = executableDir();
    if (!exeDir.empty()) {
        auto candidate = exeDir / exeRelative;
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return std::filesystem::absolute(cwdRelative);
}

static std::string readFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw IOError("Cannot open file: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::string escapeForCpp(const std::string& src) {
    std::string result;
    result.reserve(src.size());
    for (char c : src) {
        switch (c) {
            case '\\': result += "\\\\"; break;
            case '"':  result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:   result += c; break;
        }
    }
    return result;
}

int compileFile(const std::string& filename, const std::string& outputPath) {
    std::string src;
    try {
        src = readFile(filename);
    } catch (const std::exception& e) {
        std::cerr << "\033[31;1mError: " << e.what() << "\033[0m\n";
        return 1;
    }

    std::string stem = std::filesystem::path(filename).stem().string();
    std::string out = outputPath.empty() ? stem : outputPath;

    // Validate the source before shelling out: `--compile` embeds the text and
    // parses it at run time, so without this check an invalid program would
    // still "build" and only fail when executed.
    try {
        Lexer validator(src, filename);
        auto tokens = validator.tokenize();
        Parser parser(std::move(tokens));
        parser.parse();
    } catch (const SulfurError& e) {
        std::cerr << filename << ":" << e.line << ":" << e.col
                  << ": error [" << e.code << "]: " << e.what() << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    std::filesystem::path tempDir = std::filesystem::temp_directory_path();
    std::string tmpCpp = (tempDir / ("sulfur_compile_" + stem + ".cpp")).string();
#ifdef _WIN32
    if (out.size() < 4 || out.substr(out.size() - 4) != ".exe") {
        out += ".exe";
    }
    std::string tmpBin = (tempDir / ("sulfur_compile_" + stem + ".exe")).string();
#else
    std::string tmpBin = (tempDir / ("sulfur_compile_" + stem + "_bin")).string();
#endif

    std::string includePath = resolveLayoutPath("include", "../include").string();
    std::string sulfurLibPath = resolveLayoutPath("build", ".").string();

#ifdef SFPP_SOURCE_INCLUDE_DIR
    // Out-of-tree build directory: fall back to the source tree's headers.
    if (!std::filesystem::exists(std::filesystem::path(includePath) / "interpreter.hpp")) {
        std::filesystem::path sourceInclude{SFPP_SOURCE_INCLUDE_DIR};
        if (std::filesystem::exists(sourceInclude / "interpreter.hpp")) {
            includePath = sourceInclude.string();
        }
    }
#endif

    // The generated binary embeds the source but not its imports. Bake in the
    // source directory, its project root, and the repository/install root that
    // contains `std/`, so `import` still resolves after the binary is run from a
    // different working directory.
    std::string srcDir = std::filesystem::absolute(filename).parent_path().string();
    std::string stdRoot;
    {
        std::vector<std::filesystem::path> candidates = {
            std::filesystem::absolute("."),
            executableDir().parent_path(),
            executableDir(),
        };
#ifdef SFPP_SOURCE_STD_DIR
        candidates.push_back(std::filesystem::path(SFPP_SOURCE_STD_DIR).parent_path());
#endif
        for (const auto& candidate : candidates) {
            if (!candidate.empty() && std::filesystem::exists(candidate / "std")) {
                stdRoot = candidate.string();
                break;
            }
        }
    }
    std::string searchPaths;
    searchPaths += "        interp.addModuleSearchPath(\"" + escapeForCpp(srcDir) + "\");\n";
    {
        auto projectRoot = std::filesystem::path(srcDir).parent_path().string();
        if (!projectRoot.empty() && projectRoot != srcDir) {
            searchPaths += "        interp.addModuleSearchPath(\"" + escapeForCpp(projectRoot) + "\");\n";
        }
    }
    if (!stdRoot.empty()) {
        searchPaths += "        interp.addModuleSearchPath(\"" + escapeForCpp(stdRoot) + "\");\n";
    }

    std::cerr << "[compiler] Generating C++ source...\n";
    {
        std::ofstream ofs(tmpCpp);
        if (!ofs) {
            std::cerr << "\033[31;1mError: Cannot create temporary file: " << tmpCpp << "\033[0m\n";
            return 1;
        }
        ofs << "#include \"interpreter.hpp\"\n"
            << "#include \"lexer.hpp\"\n"
            << "#include \"parser.hpp\"\n"
            << "#include \"error.hpp\"\n"
            << "#include \"diagnostic.hpp\"\n"
            << "#include <iostream>\n"
            << "#include <string>\n\n"
            << "static const char* sfppSource = \"" << escapeForCpp(src) << "\";\n\n"
            << "int main() {\n"
            << "    try {\n"
            << "        Lexer lex(sfppSource, \"" << stem << ".sfpp\");\n"
            << "        auto tokens = lex.tokenize();\n"
            << "        Parser par(std::move(tokens));\n"
            << "        auto stmts = par.parse();\n"
            << "        Interpreter interp(false, false);\n"
            << "        interp.injectBuiltinsIntoGlobal();\n"
            << searchPaths
            << "        interp.run(stmts, \"" << stem << ".sfpp\");\n"
            << "    } catch (SulfurError& e) {\n"
            << "        Diagnostic d{\n"
            << "            (e.code.rfind(\"FE_\", 0) == 0) ? DiagnosticSeverity::FATAL :\n"
            << "            (e.code.rfind(\"W_\", 0) == 0) ? DiagnosticSeverity::WARNING :\n"
            << "            DiagnosticSeverity::ERROR,\n"
            << "            e.code, e.what(), \"" << stem << ".sfpp\", e.line, e.col, 1, e.hint\n"
            << "        };\n"
            << "        DiagnosticEngine::render(d, std::cerr, true);\n"
            << "        return 1;\n"
            << "    } catch (std::exception& e) {\n"
            << "        std::cerr << \"\\033[31;1mError: \" << e.what() << \"\\033[0m\\n\";\n"
            << "        return 1;\n"
            << "    }\n"
            << "    return 0;\n"
            << "}\n";
    }

    std::cerr << "[compiler] Compiling to native binary...\n";
    std::string rpathFlags;
#ifndef _WIN32
    // libsulfur is linked as a shared library, so the output binary needs an rpath
    // (or the user must export LD_LIBRARY_PATH). Bake it in so `--compile` really
    // produces a runnable binary out of the box.
    rpathFlags = " -Wl,-rpath,\"" + sulfurLibPath + "\"";
#endif
    std::string compileCmd = "g++ -std=c++17 -O2"
        " -I \"" + includePath + "\""
        " -o \"" + tmpBin + "\""
        " \"" + tmpCpp + "\""
        " -L \"" + sulfurLibPath + "\""
        + rpathFlags +
        " -lsulfur -lpthread 2>&1";

    int ret = std::system(compileCmd.c_str());
    std::filesystem::remove(tmpCpp);
    if (ret != 0) {
        std::cerr << "\033[31;1mError: Compilation failed.\033[0m\n";
        return 1;
    }

    try {
        auto parent = std::filesystem::path(out).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent);
        }
        std::filesystem::copy_file(tmpBin, out, std::filesystem::copy_options::overwrite_existing);
#ifndef _WIN32
        std::filesystem::permissions(out,
            std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec,
            std::filesystem::perm_options::add);
#endif
    } catch (const std::exception& e) {
        std::cerr << "\033[31;1mError: Failed to copy binary: " << e.what() << "\033[0m\n";
        std::filesystem::remove(tmpBin);
        return 1;
    }

    std::filesystem::remove(tmpBin);

#ifdef _WIN32
    std::string dllSrc = sulfurLibPath + "/libsulfur.dll";
    std::string outDir = std::filesystem::path(out).parent_path().string();
    if (outDir.empty()) outDir = ".";
    std::string dllDst = outDir + "/libsulfur.dll";
    if (std::filesystem::exists(dllSrc) && dllSrc != dllDst) {
        try {
            std::filesystem::copy_file(dllSrc, dllDst, std::filesystem::copy_options::overwrite_existing);
        } catch (...) {}
    }
#endif

    std::string stdSrc = "src/stdlib";
    std::string stdDst = std::filesystem::path(out).parent_path().string();
    if (stdDst.empty()) stdDst = ".";
    stdDst += "/std";

    if (std::filesystem::exists(stdSrc)) {
        try {
            std::filesystem::copy(stdSrc, stdDst,
                std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
        } catch (...) {}
    }

    std::cerr << "[compiler] Done: " << out << "\n";
    return 0;
}

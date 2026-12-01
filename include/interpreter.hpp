#pragma once
#include <memory>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <iostream>
#include "ast.hpp"
#include "value.hpp"
#include "environment.hpp"
#include "gc.hpp"

class Interpreter {
public:
    explicit Interpreter(bool debugMode = false, bool forceJIT = false);
    ~Interpreter();

    void run(const std::vector<StmtPtr>& stmts, const std::string& filepath = "");
    void injectBuiltinsIntoGlobal();
    void registerVirtualFile(const std::string& path, const std::string& content);
    std::optional<std::string> readVirtualFile(const std::string& path);
    void setStdout(std::ostream* out) { stdout_ = out; }
    void setStderr(std::ostream* err) { stderr_ = err; }
    void setStdin(std::istream* in)   { stdin_  = in; }

    // Extra directories consulted when resolving `import` paths (after the
    // cwd-relative and executable-relative locations). Used by `--compile` so
    // the generated binary can still find the standard library and the source
    // project's local modules.
    void addModuleSearchPath(const std::string& dir) { moduleSearchPaths_.push_back(dir); }

    // REPL: evaluate a single expression and return its value
    ValuePtr evalREPLExpr(const Expr& expr);

    void gcCollect(int generation = -1);
    void gcMinorCollect();
    void gcMajorCollect();
    size_t gcYoungCount() const;
    size_t gcOldCount() const;
    size_t gcTotalTracked() const;

    struct StackFrame {
        std::string functionName;
        std::string filename;
        int line;
    };
    const std::vector<StackFrame>& callStack() const { return callStack_; }
    void printTraceback(std::ostream& os = std::cerr) const;

private:
    std::shared_ptr<Environment> globalEnv_;
    std::shared_ptr<Environment> currentEnv_;

    std::vector<StackFrame> callStack_;
    int maxCallDepth_ = 500;

    sulfur::GC& gc_;

    // Private registry for native builtins, not exposed globally to users
    ValuePtr builtinsRegistry_;
    bool debugMode_;
    bool forceJIT_;
    std::ostream* stdout_;
    std::ostream* stderr_;
    std::istream* stdin_;

    // Deferred blocks stack
    std::vector<std::vector<Stmt*>> deferStack_;

    // Current file stack
    std::vector<std::string> fileStack_;
    std::string currentFile() const { return fileStack_.empty() ? "" : fileStack_.back(); }

    // Extra import search directories (see addModuleSearchPath).
    std::vector<std::string> moduleSearchPaths_;

    std::unordered_map<std::string, std::string> virtualFiles_;
    std::unordered_set<std::string> embeddedVirtualFiles_;
    void writeVirtualFile(const std::string& path, const std::string& content, bool append = false);
    std::vector<std::string> listVirtualFiles(const std::string& path) const;

    // Registry for modules that export themselves
    std::unordered_map<std::string, ValuePtr> exportedModules_;

    // Native module support (C API modules)
    struct NativeModule {
        std::string name;
        void* handle;  // dlopen handle
        ValuePtr moduleDict;
    };
    std::unordered_map<std::string, NativeModule> nativeModules_;

    // Alias registry: maps alias name -> {paramCount, expansionTemplate}
    struct AliasEntry {
        std::vector<std::string> paramNames;
        std::string expansion; // template with parameter names
    };
    std::unordered_map<std::string, AliasEntry> aliasRegistry_;

    // Names declared with `interface X { ... }`. They are registered in the
    // scope as null, so without this set a heritage entry could not tell a
    // declared interface from a typo or a forward reference.
    std::unordered_set<std::string> interfaceNames_;

    // Execute statement
    void execStmt(const Stmt& s);
    void execBlock(const BlockStmt& b, std::shared_ptr<Environment> env = nullptr);
    void execVarDecl(const VarDeclStmt& s);
    void execFnDecl(const FnDeclStmt& s);
    void execClassDecl(const ClassDeclStmt& s);
    void execStructDecl(const StructDeclStmt& s);
    void execInterfaceDecl(const InterfaceDeclStmt& s);
    ValuePtr evalStructLit(const StructLitExpr& e);
    // Shared class instantiation: field defaults, constructor, lifecycle hooks.
    ValuePtr instantiateClass(const std::shared_ptr<ClassDef>& def,
                              std::vector<ValuePtr> args,
                              std::map<std::string, ValuePtr> named, int line);
    void execIf(const IfStmt& s);
    void execWhile(const WhileStmt& s);
    void execFor(const ForStmt& s);
    void execForCStyle(const ForCStyleStmt& s);
    void execReturn(const ReturnStmt& s);
    void execThrow(const ThrowStmt& s);
    void execStreamOut(const StreamOutStmt& s);

    void execImport(const ImportStmt& s);
    void execExport(const ExportStmt& s);
    void execExpose(const ExposeStmt& s);
    void execOverwrite(const OverwriteStmt& s);
    void execUnsafe(const UnsafeStmt& s);
    void execDefer(const DeferStmt& s);
    void execTryCatch(const TryCatchStmt& s);
    void execMatch(const MatchStmt& s);
    void execDestructure(const DestructureStmt& s);

    // Evaluate expression
    ValuePtr evalExpr(const Expr& e);
    ValuePtr evalIntLit(const IntLitExpr& e);
    ValuePtr evalFloatLit(const FloatLitExpr& e);
    ValuePtr evalBoolLit(const BoolLitExpr& e);
    ValuePtr evalNullLit(const NullLitExpr& e);
    ValuePtr evalStringLit(const StringLitExpr& e);
    ValuePtr evalCharLit(const CharLitExpr& e);
    ValuePtr evalPSString(const PSStringExpr& e);
    ValuePtr evalIdent(const IdentExpr& e);
    ValuePtr evalBinary(const BinaryExpr& e);
    ValuePtr evalUnary(const UnaryExpr& e);
    ValuePtr evalAssign(const AssignExpr& e);
    ValuePtr evalCall(const CallExpr& e);
    ValuePtr evalIndex(const IndexExpr& e);
    ValuePtr evalMember(const MemberExpr& e);
    ValuePtr evalPipeline(const PipelineExpr& e);
    ValuePtr evalNullCoal(const NullCoalExpr& e);
    ValuePtr evalListLit(const ListLitExpr& e);
    ValuePtr evalDictLit(const DictLitExpr& e);
    ValuePtr evalNew(const NewExpr& e);
    ValuePtr evalTernary(const TernaryExpr& e);
    ValuePtr evalDelete(const DeleteExpr& e);
    ValuePtr evalMatchExpr(const MatchExpr& e);
    ValuePtr evalRangeExpr(const RangeExpr& e);
    ValuePtr evalTypeGuardExpr(const TypeGuardExpr& e);

    // Pattern matching helpers
    bool matchPattern(const ValuePtr& val, const ExprPtr& pattern);
    bool checkTypeGuard(const ValuePtr& val, const std::string& typeName, const std::string& varName);
    bool checkRange(const ValuePtr& val, const RangeExpr* range);

    // Function call helpers
    ValuePtr callFunction(std::shared_ptr<FunctionValue> fn,
                          std::vector<ValuePtr> args, int line);
    ValuePtr callFunctionNamed(std::shared_ptr<FunctionValue> fn,
                               std::vector<ValuePtr> args,
                               std::map<std::string, ValuePtr> named, int line);
    ValuePtr callMethod(std::shared_ptr<ClassInstance> inst,
                        const std::string& name,
                        std::vector<ValuePtr> args, int line);
    ValuePtr callMethodNamed(std::shared_ptr<ClassInstance> inst,
                             const std::string& name,
                             std::vector<ValuePtr> args,
                             std::map<std::string, ValuePtr> named, int line);
    // Class whose method is running, so `super.x()` starts at its parent.
    std::shared_ptr<ClassDef> superAncestor() const;
    // Invoke `name` on `inst`, starting lookup at `start` (used by `super`).
    ValuePtr callMethodOnDef(std::shared_ptr<ClassInstance> inst,
                             std::shared_ptr<ClassDef> start,
                             const std::string& name,
                             std::vector<ValuePtr> args,
                             std::map<std::string, ValuePtr> named, int line);
    // Shared method-invocation path: bridging, depth guard, arg binding, body.
    ValuePtr invokeMethodFn(std::shared_ptr<ClassInstance> inst,
                            std::shared_ptr<FunctionValue> fn,
                            const std::string& name,
                            std::vector<ValuePtr> args,
                            std::map<std::string, ValuePtr> named, int line);
    ValuePtr bindMethodToInstance(std::shared_ptr<ClassInstance> inst,
                                  std::shared_ptr<FunctionValue> fn) const;



    // Built-in methods on values
    ValuePtr callBuiltinMethod(ValuePtr obj, const std::string& method,
                               std::vector<ValuePtr> args, int line);

    // Standard library / built-in functions
    void registerBuiltins();

    // Native module loading (C API)
    ValuePtr loadNativeModule(const std::string& name, const std::string& path);
    ValuePtr initNativeModule(const std::string& name, void* handle);
    void unloadNativeModule(const std::string& name);
    bool tryLoadNativeModule(const std::string& pkgPath, const std::string& alias,
                             bool noLibName, const std::function<void(ValuePtr)>& defineExports);

    // Output helpers
    void print(const std::string& s);
    void printErr(const std::string& s);
    std::string readLine();

    // Arithmetic helpers
    ValuePtr applyBinaryArith(const std::string& op, ValuePtr l, ValuePtr r, int line);
    ValuePtr applyBinaryCompare(const std::string& op, ValuePtr l, ValuePtr r, int line);

    // Env push/pop
    void pushEnv();
    void popEnv();

    // Debug trace
    void trace(const std::string& msg);

    // Kept-alive ASTs for imported modules
    std::vector<std::vector<StmtPtr>> moduleASTs_;

    // Simulated hardware and memory states
    std::unordered_map<int64_t, ValuePtr> virtualRAM_;
    std::unordered_map<int, int> gpioStates_;
    std::unordered_map<int, int> gpioModes_;
    // I2C/SPI/UART/PWM simulation state (host only; embedded backend overrides)
    std::unordered_map<int, std::unordered_map<int, std::unordered_map<int, int>>> i2cRegisters_; // bus -> (addr -> (reg -> val))
    std::unordered_map<int, int> pwmDuty_;
    int64_t nextAddress_ = 0x1000;

    // GC root tracing
    void traceRoots(std::unordered_set<sulfur::GCObject*>& visited);
};

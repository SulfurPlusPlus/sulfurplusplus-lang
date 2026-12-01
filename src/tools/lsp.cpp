// src/tools/lsp.cpp — Sulfur++ Language Server (LSP 3.17, JSON-RPC 2.0)
//
// A self-contained, spec-compliant language server for Sulfur++.
//
// Protocol output goes to stdout and *only* stdout (framed responses and
// notifications). Diagnostics for the developer may go to stderr; nothing
// else is ever written to stdout.
//
// Position encoding: LSP `character` offsets are interpreted as UTF-16 code
// units (the LSP default). See docs/LSP.md for details.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "ast.hpp"
#include "diagnostic.hpp"
#include "error.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "semantic/analyzer.hpp"
#include "semantic/symbol_table.hpp"
#include "semantic/type.hpp"
#include "version.hpp"

// ===========================================================================
// Minimal JSON (RFC 8259 subset used by LSP)
// ===========================================================================
namespace json {

enum class JType { Null, Bool, Number, String, Array, Object };

void appendUtf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) {
        out.push_back((char)cp);
    } else if (cp <= 0x7FF) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

void escapeString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof b, "\\u%04x", (int)c);
                    out += b;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    out.push_back('"');
}

struct Value {
    JType type = JType::Null;
    bool bval = false;
    double dval = 0.0;
    std::string raw;   // original text for numbers (so ids echo exactly)
    std::string sval;  // string payload
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    static Value mknull() { return Value{}; }
    static Value mkbool(bool b) { Value v; v.type = JType::Bool; v.bval = b; return v; }
    static Value mkint(long long n) {
        Value v; v.type = JType::Number; v.dval = (double)n; v.raw = std::to_string(n);
        return v;
    }
    static Value mknum(double n) {
        Value v; v.type = JType::Number; v.dval = n;
        char buf[40]; std::snprintf(buf, sizeof buf, "%.17g", n); v.raw = buf;
        return v;
    }
    static Value mkstr(std::string s) { Value v; v.type = JType::String; v.sval = std::move(s); return v; }
    static Value mkarray() { Value v; v.type = JType::Array; return v; }
    static Value mkobject() { Value v; v.type = JType::Object; return v; }

    void push(Value v) { type = JType::Array; arr.push_back(std::move(v)); }
    void set(const std::string& k, Value v) {
        if (type != JType::Object) type = JType::Object;
        for (auto& m : obj) {
            if (m.first == k) { m.second = std::move(v); return; }
        }
        obj.emplace_back(k, std::move(v));
    }
    const Value* find(const std::string& k) const {
        if (type != JType::Object) return nullptr;
        for (auto& m : obj) if (m.first == k) return &m.second;
        return nullptr;
    }
    std::string str(const std::string& def = std::string()) const {
        return type == JType::String ? sval : def;
    }
    int asInt(int def = 0) const { return type == JType::Number ? (int)dval : def; }
};

void serializeTo(const Value& v, std::string& out) {
    switch (v.type) {
        case JType::Null:   out += "null"; break;
        case JType::Bool:   out += v.bval ? "true" : "false"; break;
        case JType::Number:
            if (!v.raw.empty()) out += v.raw;
            else { char b[40]; std::snprintf(b, sizeof b, "%.17g", v.dval); out += b; }
            break;
        case JType::String: escapeString(v.sval, out); break;
        case JType::Array: {
            out.push_back('[');
            bool first = true;
            for (const auto& e : v.arr) { if (!first) out.push_back(','); first = false; serializeTo(e, out); }
            out.push_back(']');
            break;
        }
        case JType::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& m : v.obj) {
                if (!first) out.push_back(',');
                first = false;
                escapeString(m.first, out);
                out.push_back(':');
                serializeTo(m.second, out);
            }
            out.push_back('}');
            break;
        }
    }
}

std::string serialize(const Value& v) { std::string s; serializeTo(v, s); return s; }

// Recursive-descent JSON reader. Accepts the full value grammar, including
// \uXXXX escapes (with surrogate-pair assembly) and preserves number text.
class Reader {
public:
    explicit Reader(const std::string& src) : s_(src) {}
    bool parse(Value& out) {
        pos_ = 0;
        skip();
        if (!value(out)) return false;
        skip();
        return pos_ >= s_.size();
    }

private:
    const std::string& s_;
    size_t pos_ = 0;

    void skip() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') pos_++;
            else break;
        }
    }
    bool literal(const char* w, Value v, Value& out) {
        size_t n = std::strlen(w);
        if (s_.compare(pos_, n, w) != 0) return false;
        pos_ += n;
        out = std::move(v);
        return true;
    }
    bool hex4(unsigned& v) {
        if (pos_ + 4 > s_.size()) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            char c = s_[pos_++];
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else return false;
            v = (v << 4) | (unsigned)d;
        }
        return true;
    }
    bool str(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        pos_++;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char e = s_[pos_++];
                switch (e) {
                    case '"':  out.push_back('"');  break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/');  break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        unsigned cp;
                        if (!hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF &&
                            pos_ + 1 < s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            unsigned lo;
                            if (!hex4(lo)) return false;
                            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                appendUtf8(out, cp);
                                cp = lo;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return false;
                }
            } else if ((unsigned char)c < 0x20) {
                return false; // unescaped control character
            } else {
                out.push_back(c);
            }
        }
        return false;
    }
    bool number(Value& out) {
        size_t start = pos_;
        bool any = false;
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' ||
                c == 'e' || c == 'E') { pos_++; any = true; }
            else break;
        }
        if (!any) return false;
        std::string raw = s_.substr(start, pos_ - start);
        char* endp = nullptr;
        double d = std::strtod(raw.c_str(), &endp);
        if (endp != raw.c_str() + raw.size()) return false;
        Value v;
        v.type = JType::Number;
        v.dval = d;
        v.raw = raw;
        out = std::move(v);
        return true;
    }
    bool object(Value& out) {
        out = Value::mkobject();
        pos_++; // '{'
        skip();
        if (pos_ < s_.size() && s_[pos_] == '}') { pos_++; return true; }
        while (true) {
            skip();
            std::string key;
            if (!str(key)) return false;
            skip();
            if (pos_ >= s_.size() || s_[pos_] != ':') return false;
            pos_++;
            Value v;
            if (!value(v)) return false;
            out.set(key, std::move(v));
            skip();
            if (pos_ >= s_.size()) return false;
            if (s_[pos_] == ',') { pos_++; continue; }
            if (s_[pos_] == '}') { pos_++; return true; }
            return false;
        }
    }
    bool array(Value& out) {
        out = Value::mkarray();
        pos_++; // '['
        skip();
        if (pos_ < s_.size() && s_[pos_] == ']') { pos_++; return true; }
        while (true) {
            Value v;
            if (!value(v)) return false;
            out.arr.push_back(std::move(v));
            skip();
            if (pos_ >= s_.size()) return false;
            if (s_[pos_] == ',') { pos_++; continue; }
            if (s_[pos_] == ']') { pos_++; return true; }
            return false;
        }
    }
    bool value(Value& out) {
        skip();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        switch (c) {
            case '{': return object(out);
            case '[': return array(out);
            case '"': { std::string t; if (!str(t)) return false; out = Value::mkstr(std::move(t)); return true; }
            case 't': return literal("true", Value::mkbool(true), out);
            case 'f': return literal("false", Value::mkbool(false), out);
            case 'n': return literal("null", Value::mknull(), out);
            default:  return number(out);
        }
    }
};

} // namespace json

// ===========================================================================
// Small helpers
// ===========================================================================
namespace {

std::string jsonStr(const json::Value* v, const std::string& def = std::string()) {
    return (v && v->type == json::JType::String) ? v->sval : def;
}
int jsonInt(const json::Value* v, int def = 0) {
    return (v && v->type == json::JType::Number) ? (int)v->dval : def;
}

bool isIdentChar(char c) {
    unsigned char u = (unsigned char)c;
    return std::isalnum(u) || c == '_';
}

// Byte length and UTF-16 code-unit width of the UTF-8 sequence starting with
// lead byte `c`. Returns {length, units}.
std::pair<size_t, int> utf8Width(unsigned char c) {
    if (c < 0x80) return {1, 1};
    if ((c >> 5) == 0x6) return {2, 1};
    if ((c >> 4) == 0xE) return {3, 1};
    if ((c >> 3) == 0x1E) return {4, 2};
    return {1, 1};
}

// LSP position (0-based line, UTF-16 character) -> byte offset in `text`.
size_t posToOffset(const std::string& text, int line, int character) {
    if (line < 0) line = 0;
    if (character < 0) character = 0;
    size_t off = 0;
    int curLine = 0;
    while (off < text.size() && curLine < line) {
        if (text[off] == '\n') curLine++;
        off++;
    }
    int u16 = 0;
    size_t p = off;
    while (p < text.size() && text[p] != '\n' && u16 < character) {
        auto w = utf8Width((unsigned char)text[p]);
        if (u16 + w.second > character) break; // never split a surrogate pair
        p += std::min(w.first, text.size() - p);
        u16 += w.second;
    }
    return p;
}

struct Pos { int line; int character; };

// Byte offset -> LSP position (0-based line, UTF-16 character).
Pos offsetToPos(const std::string& text, size_t off) {
    if (off > text.size()) off = text.size();
    int line = 0, ch = 0;
    size_t i = 0;
    while (i < off) {
        unsigned char c = (unsigned char)text[i];
        if (c == '\n') { line++; ch = 0; i++; continue; }
        auto w = utf8Width(c);
        i += std::min(w.first, text.size() - i);
        ch += w.second;
    }
    return {line, ch};
}

// Identifier surrounding byte offset `off` (treating a caret just after a word
// as being inside it).
struct Word { bool ok = false; std::string text; size_t start = 0; size_t end = 0; };

Word wordAt(const std::string& text, size_t off) {
    size_t a = off;
    if (a > 0 && a <= text.size()) {
        bool cur = a < text.size() && isIdentChar(text[a]);
        bool prev = isIdentChar(text[a - 1]);
        if (!cur && prev) a--;
    }
    if (a >= text.size() || !isIdentChar(text[a])) return {};
    size_t s = a, e = a;
    while (s > 0 && isIdentChar(text[s - 1])) s--;
    while (e < text.size() && isIdentChar(text[e])) e++;
    if (s == e) return {};
    Word w;
    w.ok = true;
    w.text = text.substr(s, e - s);
    w.start = s;
    w.end = e;
    return w;
}

} // namespace

// ===========================================================================
// AST helpers: line spans, symbol indexing, document symbols
// ===========================================================================
namespace {

int exprMaxLine(const Expr& e);

int stmtMaxLine(const Stmt& st) {
    int m = 0;
    std::visit([&](const auto& n) {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, BlockStmt>) {
            for (const auto& c : n.stmts) if (c) m = std::max(m, stmtMaxLine(*c));
        } else if constexpr (std::is_same_v<T, VarDeclStmt>) {
            m = n.line; if (n.initializer) m = std::max(m, exprMaxLine(*n.initializer));
        } else if constexpr (std::is_same_v<T, FnDeclStmt>) {
            m = n.line; for (const auto& d : n.paramDefaults) if (d) m = std::max(m, exprMaxLine(*d));
            if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, ClassDeclStmt>) {
            m = n.line; for (const auto& c : n.members) if (c) m = std::max(m, stmtMaxLine(*c));
        } else if constexpr (std::is_same_v<T, StructDeclStmt>) {
            m = n.line;
        } else if constexpr (std::is_same_v<T, InterfaceDeclStmt>) {
            m = n.line; for (const auto& c : n.methods) m = std::max(m, c.line);
        } else if constexpr (std::is_same_v<T, IfStmt>) {
            m = n.line; if (n.cond) m = std::max(m, exprMaxLine(*n.cond));
            if (n.thenBranch) m = std::max(m, stmtMaxLine(*n.thenBranch));
            if (n.elseBranch) m = std::max(m, stmtMaxLine(*n.elseBranch));
        } else if constexpr (std::is_same_v<T, WhileStmt>) {
            m = n.line; if (n.cond) m = std::max(m, exprMaxLine(*n.cond));
            if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, ForStmt>) {
            m = n.line; if (n.iterable) m = std::max(m, exprMaxLine(*n.iterable));
            if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, ForCStyleStmt>) {
            m = n.line; if (n.init) m = std::max(m, stmtMaxLine(*n.init));
            if (n.cond) m = std::max(m, exprMaxLine(*n.cond));
            if (n.post) m = std::max(m, exprMaxLine(*n.post));
            if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, ReturnStmt>) {
            m = n.line; if (n.value) m = std::max(m, exprMaxLine(*n.value));
        } else if constexpr (std::is_same_v<T, ExprStmt>) {
            m = n.line; if (n.expr) m = std::max(m, exprMaxLine(*n.expr));
        } else if constexpr (std::is_same_v<T, StreamOutStmt>) {
            m = n.line; if (n.value) m = std::max(m, exprMaxLine(*n.value));
            if (n.target) m = std::max(m, exprMaxLine(*n.target));
        } else if constexpr (std::is_same_v<T, TryCatchStmt>) {
            m = n.line; if (n.tryBody) m = std::max(m, stmtMaxLine(*n.tryBody));
            if (n.catchBody) m = std::max(m, stmtMaxLine(*n.catchBody));
            if (n.finallyBody) m = std::max(m, stmtMaxLine(*n.finallyBody));
        } else if constexpr (std::is_same_v<T, UnsafeStmt>) {
            m = n.line; if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, DeferStmt>) {
            m = n.line; if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, MatchStmt>) {
            m = n.line; if (n.value) m = std::max(m, exprMaxLine(*n.value));
            for (const auto& c : n.cases) if (c.body) m = std::max(m, stmtMaxLine(*c.body));
        } else if constexpr (std::is_same_v<T, ThrowStmt>) {
            m = n.line; if (n.value) m = std::max(m, exprMaxLine(*n.value));
        } else if constexpr (std::is_same_v<T, DestructureStmt>) {
            m = n.line; if (n.initializer) m = std::max(m, exprMaxLine(*n.initializer));
        } else {
            m = n.line;
        }
    }, st.data);
    return m;
}

int exprMaxLine(const Expr& e) {
    int m = e.line();
    std::visit([&](const auto& n) {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, BinaryExpr>) {
            if (n.left) m = std::max(m, exprMaxLine(*n.left));
            if (n.right) m = std::max(m, exprMaxLine(*n.right));
        } else if constexpr (std::is_same_v<T, UnaryExpr>) {
            if (n.operand) m = std::max(m, exprMaxLine(*n.operand));
        } else if constexpr (std::is_same_v<T, AssignExpr>) {
            if (n.target) m = std::max(m, exprMaxLine(*n.target));
            if (n.value) m = std::max(m, exprMaxLine(*n.value));
        } else if constexpr (std::is_same_v<T, CallExpr>) {
            if (n.callee) m = std::max(m, exprMaxLine(*n.callee));
            for (const auto& a : n.args) if (a) m = std::max(m, exprMaxLine(*a));
            for (const auto& a : n.namedArgs) if (a.second) m = std::max(m, exprMaxLine(*a.second));
        } else if constexpr (std::is_same_v<T, IndexExpr>) {
            if (n.object) m = std::max(m, exprMaxLine(*n.object));
            if (n.index) m = std::max(m, exprMaxLine(*n.index));
        } else if constexpr (std::is_same_v<T, MemberExpr>) {
            if (n.object) m = std::max(m, exprMaxLine(*n.object));
        } else if constexpr (std::is_same_v<T, PipelineExpr>) {
            if (n.left) m = std::max(m, exprMaxLine(*n.left));
            if (n.right) m = std::max(m, exprMaxLine(*n.right));
        } else if constexpr (std::is_same_v<T, NullCoalExpr>) {
            if (n.left) m = std::max(m, exprMaxLine(*n.left));
            if (n.right) m = std::max(m, exprMaxLine(*n.right));
        } else if constexpr (std::is_same_v<T, ListLitExpr>) {
            for (const auto& x : n.elements) if (x) m = std::max(m, exprMaxLine(*x));
        } else if constexpr (std::is_same_v<T, DictLitExpr>) {
            for (const auto& p : n.pairs) {
                if (p.first) m = std::max(m, exprMaxLine(*p.first));
                if (p.second) m = std::max(m, exprMaxLine(*p.second));
            }
        } else if constexpr (std::is_same_v<T, StructLitExpr>) {
            if (n.typeExpr) m = std::max(m, exprMaxLine(*n.typeExpr));
            for (const auto& f : n.fields) if (f.second) m = std::max(m, exprMaxLine(*f.second));
        } else if constexpr (std::is_same_v<T, LambdaExpr>) {
            for (const auto& d : n.paramDefaults) if (d) m = std::max(m, exprMaxLine(*d));
            if (n.body) m = std::max(m, stmtMaxLine(*n.body));
        } else if constexpr (std::is_same_v<T, NewExpr>) {
            for (const auto& a : n.args) if (a) m = std::max(m, exprMaxLine(*a));
            for (const auto& a : n.namedArgs) if (a.second) m = std::max(m, exprMaxLine(*a.second));
        } else if constexpr (std::is_same_v<T, TernaryExpr>) {
            if (n.cond) m = std::max(m, exprMaxLine(*n.cond));
            if (n.thenExpr) m = std::max(m, exprMaxLine(*n.thenExpr));
            if (n.elseExpr) m = std::max(m, exprMaxLine(*n.elseExpr));
        } else if constexpr (std::is_same_v<T, MatchExpr>) {
            if (n.value) m = std::max(m, exprMaxLine(*n.value));
            for (const auto& c : n.cases) {
                for (const auto& p : c.patterns) if (p) m = std::max(m, exprMaxLine(*p));
                if (c.body) m = std::max(m, stmtMaxLine(*c.body));
            }
        } else if constexpr (std::is_same_v<T, AddrOfExpr> || std::is_same_v<T, DerefExpr> ||
                             std::is_same_v<T, DeleteExpr>) {
            if (n.operand) m = std::max(m, exprMaxLine(*n.operand));
        } else if constexpr (std::is_same_v<T, RangeExpr>) {
            if (n.start) m = std::max(m, exprMaxLine(*n.start));
            if (n.end) m = std::max(m, exprMaxLine(*n.end));
        } else if constexpr (std::is_same_v<T, PSStringExpr>) {
            for (const auto& s : n.segments) if (s.isExpr && s.expr) m = std::max(m, exprMaxLine(*s.expr));
        }
    }, e.data);
    return m;
}

std::string fnSignature(const FnDeclStmt& fn) {
    std::string s = "seq " + (fn.name.empty() ? std::string("<anonymous>") : fn.name) + "(";
    for (size_t i = 0; i < fn.params.size(); i++) {
        if (i) s += ", ";
        s += fn.params[i].first;
        if (!fn.params[i].second.empty()) s += ": " + fn.params[i].second;
    }
    s += ")";
    if (!fn.retType.empty()) s += ": " + fn.retType;
    return s;
}

// LSP SymbolKind values.
enum : int {
    SK_Module = 2,
    SK_Class = 5,
    SK_Method = 6,
    SK_Field = 8,
    SK_Interface = 11,
    SK_Function = 12,
    SK_Variable = 13,
    SK_Struct = 23,
};

struct Sym {
    std::string name;
    std::string detail;   // signature / type description
    std::string typeStr;  // declared type, if known
    int kind = SK_Variable;
    int line = 0;         // 1-based declaration line (0 = unknown)
};

} // namespace

// ===========================================================================
// The server
// ===========================================================================
class SulfurLSP {
public:
    int run() {
        std::string body;
        while (readMessage(body)) {
            json::Value msg;
            if (!json::Reader(body).parse(msg)) {
                send(makeError(json::Value::mknull(), -32700, "Parse error"));
                continue;
            }
            const json::Value* methodV = msg.find("method");
            const json::Value* idV = msg.find("id");
            if (!methodV || methodV->type != json::JType::String) {
                // Not a request/notification we initiated a response to — ignore.
                continue;
            }
            const std::string method = methodV->sval;
            const bool isRequest = (idV != nullptr);

            if (method == "exit") {
                return shutdownSeen_ ? 0 : 1;
            }
            if (shutdownSeen_) {
                if (isRequest) send(makeError(*idV, -32600, "Server is shutting down"));
                continue;
            }

            if (method == "initialize") {
                if (isRequest) handleInitialize(*idV, msg);
            } else if (method == "initialized") {
                // notification, no-op
            } else if (method == "shutdown") {
                shutdownSeen_ = true;
                if (isRequest) send(makeResult(*idV, json::Value::mknull()));
            } else if (method == "textDocument/didOpen") {
                handleDidOpen(msg);
            } else if (method == "textDocument/didChange") {
                handleDidChange(msg);
            } else if (method == "textDocument/didClose") {
                handleDidClose(msg);
            } else if (method == "textDocument/completion") {
                if (isRequest) handleCompletion(*idV, msg);
            } else if (method == "textDocument/hover") {
                if (isRequest) handleHover(*idV, msg);
            } else if (method == "textDocument/definition") {
                if (isRequest) handleDefinition(*idV, msg);
            } else if (method == "textDocument/documentSymbol") {
                if (isRequest) handleDocumentSymbol(*idV, msg);
            } else if (method == "$/cancelRequest") {
                // ignore
            } else if (method.rfind("$/", 0) == 0) {
                // Other optional $/ notifications: ignore.
            } else {
                if (isRequest) send(makeError(*idV, -32601, "Method not found: " + method));
            }
        }
        // EOF: shut down cleanly (never hang).
        return shutdownSeen_ ? 0 : 0;
    }

private:
    struct OutDiag {
        int line = 0;      // 0-based
        int col = 0;       // 0-based (UTF-16 units)
        int length = 1;    // in characters
        int severity = 1;  // 1 error, 2 warning, 3 info
        std::string code;
        std::string message;
    };

    struct Document {
        std::string text;
        int version = 0;
        std::vector<StmtPtr> ast;
        std::vector<OutDiag> diags;
        std::unordered_map<std::string, Sym> symbols;
    };

    std::unordered_map<std::string, Document> docs_;
    bool shutdownSeen_ = false;

    // ---- Framing ----------------------------------------------------------
    bool readMessage(std::string& body) {
        std::string line;
        long long contentLength = -1;
        bool sawHeader = false;
        while (true) {
            if (!std::getline(std::cin, line)) return false; // EOF
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) {
                if (sawHeader) break;   // blank line terminates the header block
                else continue;          // tolerate stray leading blank lines
            }
            sawHeader = true;
            auto colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string key = line.substr(0, colon);
            std::string val = line.substr(colon + 1);
            size_t a = val.find_first_not_of(" \t");
            size_t b = val.find_last_not_of(" \t");
            val = (a == std::string::npos) ? std::string() : val.substr(a, b - a + 1);
            for (auto& c : key) c = (char)std::tolower((unsigned char)c);
            if (key == "content-length") {
                try { contentLength = std::stoll(val); } catch (...) { contentLength = -1; }
            }
        }
        if (contentLength < 0) return false;
        if (contentLength > (long long)64 * 1024 * 1024) return false; // sanity cap
        body.resize((size_t)contentLength);
        std::cin.read(&body[0], (std::streamsize)contentLength);
        if (std::cin.gcount() != (std::streamsize)contentLength) return false;
        return true;
    }

    void send(const json::Value& msg) {
        std::string body = json::serialize(msg);
        std::cout << "Content-Length: " << body.size() << "\r\n\r\n";
        std::cout.write(body.data(), (std::streamsize)body.size());
        std::cout.flush();
    }

    json::Value makeResult(const json::Value& id, json::Value result) {
        json::Value o = json::Value::mkobject();
        o.set("jsonrpc", json::Value::mkstr("2.0"));
        o.set("id", id);                 // echo exactly, preserving JSON type
        o.set("result", std::move(result));
        return o;
    }
    json::Value makeError(const json::Value& id, int code, const std::string& message) {
        json::Value err = json::Value::mkobject();
        err.set("code", json::Value::mkint(code));
        err.set("message", json::Value::mkstr(message));
        json::Value o = json::Value::mkobject();
        o.set("jsonrpc", json::Value::mkstr("2.0"));
        o.set("id", id);
        o.set("error", std::move(err));
        return o;
    }
    void sendNotif(const std::string& method, json::Value params) {
        json::Value o = json::Value::mkobject();
        o.set("jsonrpc", json::Value::mkstr("2.0"));
        o.set("method", json::Value::mkstr(method));
        o.set("params", std::move(params));
        send(o);
    }

    // ---- Analysis ---------------------------------------------------------
    static OutDiag fromError(const SulfurError& e) {
        OutDiag d;
        d.line = e.line > 0 ? e.line - 1 : 0;
        d.col = e.col > 0 ? e.col - 1 : 0;
        d.length = 1;
        d.severity = 1;
        d.code = e.code;
        d.message = e.what();
        return d;
    }
    static OutDiag fromDiagnostic(const Diagnostic& in) {
        OutDiag d;
        d.line = in.line > 0 ? in.line - 1 : 0;
        d.col = in.col > 0 ? in.col - 1 : 0;
        d.length = in.length > 0 ? in.length : 1;
        switch (in.severity) {
            case DiagnosticSeverity::FATAL:
            case DiagnosticSeverity::ERROR:   d.severity = 1; break;
            case DiagnosticSeverity::WARNING: d.severity = 2; break;
            default:                          d.severity = 3; break;
        }
        d.code = in.code;
        d.message = in.message;
        return d;
    }

    void analyzeDoc(Document& doc, const std::string& uri) {
        doc.diags.clear();
        doc.ast.clear();
        doc.symbols.clear();

        bool parsed = false;
        try {
            Lexer lex(doc.text, uri);
            auto toks = lex.tokenize();
            Parser parser(std::move(toks));
            doc.ast = parser.parse();
            parsed = true;
        } catch (const SulfurError& e) {
            doc.diags.push_back(fromError(e));
        } catch (const std::exception& e) {
            OutDiag d; d.code = "E_LSP_500"; d.message = e.what(); doc.diags.push_back(d);
        }

        if (!parsed) return;

        indexStmts(doc.ast, doc);

        SemanticAnalyzer sem;
        try {
            sem.analyze(doc.ast, uri);
        } catch (const SulfurError& e) {
            doc.diags.push_back(fromError(e));
        } catch (const std::exception& e) {
            OutDiag d; d.code = "E_LSP_500"; d.message = e.what(); doc.diags.push_back(d);
        }
        for (const auto& diag : sem.getDiagnostics()) doc.diags.push_back(fromDiagnostic(diag));
    }

    void publishDiagnostics(const std::string& uri, const std::vector<OutDiag>& diags) {
        json::Value params = json::Value::mkobject();
        params.set("uri", json::Value::mkstr(uri));
        json::Value arr = json::Value::mkarray();
        for (const auto& d : diags) {
            json::Value dd = json::Value::mkobject();
            json::Value start = json::Value::mkobject();
            start.set("line", json::Value::mkint(d.line));
            start.set("character", json::Value::mkint(d.col));
            json::Value end = json::Value::mkobject();
            end.set("line", json::Value::mkint(d.line));
            end.set("character", json::Value::mkint(d.col + std::max(1, d.length)));
            json::Value range = json::Value::mkobject();
            range.set("start", std::move(start));
            range.set("end", std::move(end));
            dd.set("range", std::move(range));
            dd.set("severity", json::Value::mkint(d.severity));
            if (!d.code.empty()) dd.set("code", json::Value::mkstr(d.code));
            dd.set("source", json::Value::mkstr("sulfur-lsp"));
            dd.set("message", json::Value::mkstr(d.message));
            arr.push(std::move(dd));
        }
        params.set("diagnostics", std::move(arr));
        sendNotif("textDocument/publishDiagnostics", std::move(params));
    }

    // ---- Symbol indexing --------------------------------------------------
    void addSym(Document& doc, Sym s, bool overwrite) {
        if (s.name.empty() || s.name == "<anonymous>") return;
        auto it = doc.symbols.find(s.name);
        if (it == doc.symbols.end() || overwrite) doc.symbols[s.name] = std::move(s);
    }

    void indexStmts(const std::vector<StmtPtr>& stmts, Document& doc) {
        for (const auto& sp : stmts) if (sp) indexStmt(*sp, doc);
    }

    void indexStmt(const Stmt& st, Document& doc) {
        std::visit([&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, FnDeclStmt>) {
                Sym s; s.name = n.name; s.kind = SK_Function; s.line = n.line;
                s.detail = fnSignature(n); s.typeStr = n.retType;
                addSym(doc, std::move(s), false);
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, ClassDeclStmt>) {
                Sym s; s.name = n.name; s.kind = SK_Class; s.line = n.line;
                s.detail = "class " + n.name;
                if (!n.superClass.empty()) s.detail += " : " + n.superClass;
                addSym(doc, std::move(s), false);
                for (const auto& m : n.members) if (m) indexStmt(*m, doc);
            } else if constexpr (std::is_same_v<T, StructDeclStmt>) {
                Sym s; s.name = n.name; s.kind = SK_Struct; s.line = n.line;
                s.detail = "struct " + n.name;
                addSym(doc, std::move(s), false);
                for (const auto& f : n.fields) {
                    Sym fs; fs.name = f.first; fs.kind = SK_Field; fs.line = n.line;
                    fs.typeStr = f.second; fs.detail = f.second + " " + f.first;
                    addSym(doc, std::move(fs), false);
                }
            } else if constexpr (std::is_same_v<T, InterfaceDeclStmt>) {
                Sym s; s.name = n.name; s.kind = SK_Interface; s.line = n.line;
                s.detail = "interface " + n.name;
                addSym(doc, std::move(s), false);
                for (const auto& m : n.methods) {
                    Sym ms; ms.name = m.name; ms.kind = SK_Method; ms.line = m.line;
                    ms.detail = fnSignature(m); ms.typeStr = m.retType;
                    addSym(doc, std::move(ms), false);
                }
            } else if constexpr (std::is_same_v<T, VarDeclStmt>) {
                Sym s; s.name = n.name; s.kind = SK_Variable; s.line = n.line;
                s.typeStr = n.type;
                s.detail = n.type.empty() ? ("let " + n.name) : (n.type + " " + n.name);
                addSym(doc, std::move(s), false);
            } else if constexpr (std::is_same_v<T, BlockStmt>) {
                indexStmts(n.stmts, doc);
            } else if constexpr (std::is_same_v<T, IfStmt>) {
                if (n.thenBranch) indexStmt(*n.thenBranch, doc);
                if (n.elseBranch) indexStmt(*n.elseBranch, doc);
            } else if constexpr (std::is_same_v<T, WhileStmt>) {
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, ForStmt>) {
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, ForCStyleStmt>) {
                if (n.init) indexStmt(*n.init, doc);
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, UnsafeStmt>) {
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, DeferStmt>) {
                if (n.body) indexStmt(*n.body, doc);
            } else if constexpr (std::is_same_v<T, TryCatchStmt>) {
                if (n.tryBody) indexStmt(*n.tryBody, doc);
                if (n.catchBody) indexStmt(*n.catchBody, doc);
                if (n.finallyBody) indexStmt(*n.finallyBody, doc);
            }
        }, st.data);
    }

    // ---- documentSymbol ---------------------------------------------------
    static json::Value makeSymbolObj(const std::string& name, int kind, int startLine1, int endLine1) {
        json::Value s = json::Value::mkobject();
        s.set("name", json::Value::mkstr(name));
        s.set("kind", json::Value::mkint(kind));
        json::Value start = json::Value::mkobject();
        start.set("line", json::Value::mkint(std::max(0, startLine1 - 1)));
        start.set("character", json::Value::mkint(0));
        json::Value end = json::Value::mkobject();
        end.set("line", json::Value::mkint(std::max(0, endLine1 - 1)));
        end.set("character", json::Value::mkint(0));
        json::Value range = json::Value::mkobject();
        range.set("start", std::move(start));
        range.set("end", std::move(end));
        s.set("range", range);
        s.set("selectionRange", range);
        return s;
    }

    static bool makeLeaf(const Stmt& st, json::Value& out) {
        return std::visit([&](const auto& n) -> bool {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, FnDeclStmt>) {
                int end = n.body ? stmtMaxLine(*n.body) : n.line;
                out = makeSymbolObj(n.name.empty() ? "<anonymous>" : n.name, SK_Function, n.line, std::max(n.line, end));
                return true;
            } else if constexpr (std::is_same_v<T, ClassDeclStmt>) {
                int end = n.line;
                for (const auto& m : n.members) if (m) end = std::max(end, stmtMaxLine(*m));
                out = makeSymbolObj(n.name, SK_Class, n.line, std::max(n.line, end));
                json::Value kids = json::Value::mkarray();
                for (const auto& m : n.members) {
                    if (!m) continue;
                    json::Value c;
                    if (makeLeaf(*m, c)) kids.push(std::move(c));
                }
                if (!kids.arr.empty()) out.set("children", std::move(kids));
                return true;
            } else if constexpr (std::is_same_v<T, StructDeclStmt>) {
                out = makeSymbolObj(n.name, SK_Struct, n.line, n.line);
                return true;
            } else if constexpr (std::is_same_v<T, InterfaceDeclStmt>) {
                int end = n.line;
                for (const auto& m : n.methods) end = std::max(end, m.line);
                out = makeSymbolObj(n.name, SK_Interface, n.line, std::max(n.line, end));
                return true;
            } else if constexpr (std::is_same_v<T, VarDeclStmt>) {
                int end = n.initializer ? std::max(n.line, exprMaxLine(*n.initializer)) : n.line;
                out = makeSymbolObj(n.name, SK_Variable, n.line, end);
                return true;
            } else if constexpr (std::is_same_v<T, ImportStmt>) {
                out = makeSymbolObj(n.alias.empty() ? n.pkg : n.alias, SK_Module, n.line, n.line);
                return true;
            } else {
                return false;
            }
        }, st.data);
    }

    static void collectSymbols(const Stmt& st, json::Value& arr) {
        json::Value leaf;
        if (makeLeaf(st, leaf)) { arr.push(std::move(leaf)); return; }
        std::visit([&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, BlockStmt>) {
                for (const auto& c : n.stmts) if (c) collectSymbols(*c, arr);
            } else if constexpr (std::is_same_v<T, IfStmt>) {
                if (n.thenBranch) collectSymbols(*n.thenBranch, arr);
                if (n.elseBranch) collectSymbols(*n.elseBranch, arr);
            } else if constexpr (std::is_same_v<T, WhileStmt>) {
                if (n.body) collectSymbols(*n.body, arr);
            } else if constexpr (std::is_same_v<T, ForStmt>) {
                if (n.body) collectSymbols(*n.body, arr);
            } else if constexpr (std::is_same_v<T, ForCStyleStmt>) {
                if (n.init) collectSymbols(*n.init, arr);
                if (n.body) collectSymbols(*n.body, arr);
            } else if constexpr (std::is_same_v<T, UnsafeStmt>) {
                if (n.body) collectSymbols(*n.body, arr);
            } else if constexpr (std::is_same_v<T, DeferStmt>) {
                if (n.body) collectSymbols(*n.body, arr);
            } else if constexpr (std::is_same_v<T, TryCatchStmt>) {
                if (n.tryBody) collectSymbols(*n.tryBody, arr);
                if (n.catchBody) collectSymbols(*n.catchBody, arr);
                if (n.finallyBody) collectSymbols(*n.finallyBody, arr);
            } else if constexpr (std::is_same_v<T, MatchStmt>) {
                for (const auto& c : n.cases) if (c.body) collectSymbols(*c.body, arr);
            }
        }, st.data);
    }

    // ---- Request handlers -------------------------------------------------
    void handleInitialize(const json::Value& id, const json::Value& msg) {
        (void)msg;
        json::Value caps = json::Value::mkobject();

        json::Value sync = json::Value::mkobject();
        sync.set("openClose", json::Value::mkbool(true));
        sync.set("change", json::Value::mkint(2)); // 2 = Incremental
        caps.set("textDocumentSync", std::move(sync));

        json::Value comp = json::Value::mkobject();
        json::Value trig = json::Value::mkarray();
        trig.push(json::Value::mkstr("."));
        trig.push(json::Value::mkstr(":"));
        trig.push(json::Value::mkstr("?"));
        comp.set("triggerCharacters", std::move(trig));
        comp.set("resolveProvider", json::Value::mkbool(false));
        caps.set("completionProvider", std::move(comp));

        caps.set("hoverProvider", json::Value::mkbool(true));
        caps.set("definitionProvider", json::Value::mkbool(true));
        caps.set("documentSymbolProvider", json::Value::mkbool(true));
        caps.set("workspaceSymbolProvider", json::Value::mkbool(false));

        json::Value info = json::Value::mkobject();
        info.set("name", json::Value::mkstr("sulfur-lsp"));
        info.set("version", json::Value::mkstr(__SULFUR_VERSION__));

        json::Value result = json::Value::mkobject();
        result.set("capabilities", std::move(caps));
        result.set("serverInfo", std::move(info));

        send(makeResult(id, std::move(result)));
    }

    Document* getDoc(const json::Value& params, std::string& uriOut) {
        const json::Value* td = params.find("textDocument");
        std::string uri = jsonDocUri(td);
        uriOut = uri;
        if (uri.empty()) return nullptr;
        auto it = docs_.find(uri);
        return it == docs_.end() ? nullptr : &it->second;
    }

    static std::string jsonDocUri(const json::Value* td) {
        if (!td) return {};
        return jsonStr(td->find("uri"));
    }

    void handleDidOpen(const json::Value& msg) {
        const json::Value* params = msg.find("params");
        if (!params) return;
        const json::Value* td = params->find("textDocument");
        if (!td) return;
        std::string uri = jsonStr(td->find("uri"));
        if (uri.empty()) return;
        Document& doc = docs_[uri];
        doc.text = jsonStr(td->find("text"));
        doc.version = jsonInt(td->find("version"));
        analyzeDoc(doc, uri);
        publishDiagnostics(uri, doc.diags);
    }

    void handleDidChange(const json::Value& msg) {
        const json::Value* params = msg.find("params");
        if (!params) return;
        const json::Value* td = params->find("textDocument");
        if (!td) return;
        std::string uri = jsonStr(td->find("uri"));
        if (uri.empty()) return;
        auto it = docs_.find(uri);
        if (it == docs_.end()) return;
        Document& doc = it->second;
        doc.version = jsonInt(td->find("version"));

        const json::Value* changes = params->find("contentChanges");
        if (changes && changes->type == json::JType::Array) {
            for (const auto& c : changes->arr) {
                const json::Value* range = c.find("range");
                std::string newText = jsonStr(c.find("text"));
                if (!range) {
                    // Full-content change replaces the whole document.
                    doc.text = std::move(newText);
                } else {
                    int sl = jsonInt(range->find("start") ? range->find("start")->find("line") : nullptr);
                    int sc = jsonInt(range->find("start") ? range->find("start")->find("character") : nullptr);
                    int el = jsonInt(range->find("end") ? range->find("end")->find("line") : nullptr);
                    int ec = jsonInt(range->find("end") ? range->find("end")->find("character") : nullptr);
                    size_t a = posToOffset(doc.text, sl, sc);
                    size_t b = posToOffset(doc.text, el, ec);
                    if (a > b) std::swap(a, b);
                    doc.text = doc.text.substr(0, a) + newText + doc.text.substr(b);
                }
            }
        }
        analyzeDoc(doc, uri);
        publishDiagnostics(uri, doc.diags);
    }

    void handleDidClose(const json::Value& msg) {
        const json::Value* params = msg.find("params");
        if (!params) return;
        std::string uri = jsonDocUri(params->find("textDocument"));
        if (uri.empty()) return;
        docs_.erase(uri);
        publishDiagnostics(uri, {}); // clear stale diagnostics
    }

    const Sym* resolve(const Document& doc, const std::string& name) const {
        auto it = doc.symbols.find(name);
        return it == doc.symbols.end() ? nullptr : &it->second;
    }

    // ---- completion -------------------------------------------------------
    void addCompletionItem(json::Value& arr, const std::string& label, int kind,
                           const std::string& detail, const std::string& insertText) {
        json::Value item = json::Value::mkobject();
        item.set("label", json::Value::mkstr(label));
        item.set("kind", json::Value::mkint(kind));
        if (!detail.empty()) item.set("detail", json::Value::mkstr(detail));
        if (!insertText.empty()) {
            item.set("insertText", json::Value::mkstr(insertText));
            item.set("insertTextFormat", json::Value::mkint(2)); // snippet
        }
        arr.push(std::move(item));
    }

    void fullCompletion(json::Value& arr) {
        addCompletionItem(arr, "seq", SK_Function, "Function declaration",
                          "seq ${1:name}(${2:params}) {\n\t$0\n}");
        addCompletionItem(arr, "let", 14, "Immutable variable", "let ${1:name} = ${2:value};");
        addCompletionItem(arr, "var", 14, "Mutable variable", "var ${1:name} = ${2:value};");
        addCompletionItem(arr, "dyn", 14, "Dynamic variable", "dyn ${1:name} = ${2:value};");
        addCompletionItem(arr, "class", SK_Class, "Class definition",
                          "class ${1:Name} {\n\t+1>init;\n\tseq init(${2:params}) {\n\t\t$0\n\t}\n}");
        addCompletionItem(arr, "struct", SK_Struct, "Struct definition",
                          "struct ${1:Name} {\n\t${2:field}: ${3:type};\n}");
        addCompletionItem(arr, "interface", SK_Interface, "Interface definition",
                          "interface ${1:Name} {\n\tseq ${2:method}(${3:params});\n}");
        addCompletionItem(arr, "match", 14, "Pattern matching",
                          "match (${1:expr}) {\n\t${2:pattern} => { $0 }\n\t_ => {}\n}");
        addCompletionItem(arr, "defer", 14, "Defer block (LIFO cleanup)", "defer {\n\t$0\n}");
        addCompletionItem(arr, "try", 14, "Try-catch block", "try {\n\t$0\n} catch (${1:e}) {\n\t\n}");
        addCompletionItem(arr, "unsafe", 14, "Unsafe block", "unsafe {\n\t$0\n}");
        addCompletionItem(arr, "import", SK_Module, "Import module", "import ${1:module} as ${2:alias};");
        addCompletionItem(arr, "int_64", 25, "64-bit signed integer", "");
        addCompletionItem(arr, "float_64", 25, "64-bit IEEE float", "");
        addCompletionItem(arr, "complex_128", 25, "128-bit complex number", "");
        addCompletionItem(arr, "str", 25, "UTF-8 String type", "");
        addCompletionItem(arr, "bool", 25, "Boolean type", "");
        addCompletionItem(arr, "void", 25, "Void type", "");
    }

    const ClassDeclStmt* findClass(const Document& doc, const std::string& name) const {
        for (const auto& sp : doc.ast) {
            if (!sp) continue;
            if (auto* c = std::get_if<ClassDeclStmt>(&sp->data)) if (c->name == name) return c;
        }
        return nullptr;
    }
    const StructDeclStmt* findStruct(const Document& doc, const std::string& name) const {
        for (const auto& sp : doc.ast) {
            if (!sp) continue;
            if (auto* s = std::get_if<StructDeclStmt>(&sp->data)) if (s->name == name) return s;
        }
        return nullptr;
    }

    // If the caret sits after "receiver." offer that type's members; else null.
    bool completionMembers(const Document& doc, const std::string& text, size_t off, json::Value& arr) {
        size_t p = off;
        while (p > 0 && (text[p - 1] == ' ' || text[p - 1] == '\t')) p--;
        if (p == 0 || text[p - 1] != '.') return false;
        size_t q = p - 1;
        while (q > 0 && isIdentChar(text[q - 1])) q--;
        std::string recv = text.substr(q, p - 1 - q);
        if (recv.empty()) return false;

        if (const ClassDeclStmt* c = findClass(doc, recv)) {
            for (const auto& m : c->members) {
                if (!m) continue;
                if (auto* fn = std::get_if<FnDeclStmt>(&m->data))
                    addCompletionItem(arr, fn->name, SK_Method, fnSignature(*fn), "");
                else if (auto* v = std::get_if<VarDeclStmt>(&m->data))
                    addCompletionItem(arr, v->name, SK_Field, v->type, "");
            }
            return true;
        }
        if (const StructDeclStmt* s = findStruct(doc, recv)) {
            for (const auto& f : s->fields)
                addCompletionItem(arr, f.first, SK_Field, f.second, "");
            return true;
        }
        return false;
    }

    void handleCompletion(const json::Value& id, const json::Value& msg) {
        const json::Value* params = msg.find("params");
        json::Value items = json::Value::mkarray();
        const json::Value* td = params ? params->find("textDocument") : nullptr;
        std::string uri = jsonDocUri(td);
        auto it = docs_.find(uri);
        const json::Value* pos = params ? params->find("position") : nullptr;

        bool contextHandled = false;
        if (it != docs_.end() && pos) {
            size_t off = posToOffset(it->second.text, jsonInt(pos->find("line")), jsonInt(pos->find("character")));
            contextHandled = completionMembers(it->second, it->second.text, off, items);
        }
        if (!contextHandled) fullCompletion(items);

        json::Value list = json::Value::mkobject();
        list.set("isIncomplete", json::Value::mkbool(false));
        list.set("items", std::move(items));
        send(makeResult(id, std::move(list)));
    }

    // ---- hover / definition ----------------------------------------------
    json::Value wordRange(const std::string& text, const Word& w) {
        Pos a = offsetToPos(text, w.start);
        Pos b = offsetToPos(text, w.end);
        json::Value start = json::Value::mkobject();
        start.set("line", json::Value::mkint(a.line));
        start.set("character", json::Value::mkint(a.character));
        json::Value end = json::Value::mkobject();
        end.set("line", json::Value::mkint(b.line));
        end.set("character", json::Value::mkint(b.character));
        json::Value range = json::Value::mkobject();
        range.set("start", std::move(start));
        range.set("end", std::move(end));
        return range;
    }

    void handleHover(const json::Value& id, const json::Value& msg) {
        const json::Value* params = msg.find("params");
        std::string uri;
        Document* doc = params ? getDocPublic(*params, uri) : nullptr;
        const json::Value* pos = params ? params->find("position") : nullptr;
        if (!doc || !pos) { send(makeResult(id, json::Value::mknull())); return; }

        Word w = wordAt(doc->text, posToOffset(doc->text, jsonInt(pos->find("line")), jsonInt(pos->find("character"))));
        if (!w.ok) { send(makeResult(id, json::Value::mknull())); return; }
        const Sym* sym = resolve(*doc, w.text);
        if (!sym) { send(makeResult(id, json::Value::mknull())); return; }

        std::string detail = sym->detail.empty() ? sym->name : sym->detail;
        std::string md = "```sulfur\n" + detail + "\n```";
        if (!sym->typeStr.empty() && sym->detail.find(sym->typeStr) == std::string::npos)
            md += "\n\nType: `" + sym->typeStr + "`";

        json::Value contents = json::Value::mkobject();
        contents.set("kind", json::Value::mkstr("markdown"));
        contents.set("value", json::Value::mkstr(md));
        json::Value result = json::Value::mkobject();
        result.set("contents", std::move(contents));
        result.set("range", wordRange(doc->text, w));
        send(makeResult(id, std::move(result)));
    }

    void handleDefinition(const json::Value& id, const json::Value& msg) {
        const json::Value* params = msg.find("params");
        std::string uri;
        Document* doc = params ? getDocPublic(*params, uri) : nullptr;
        const json::Value* pos = params ? params->find("position") : nullptr;
        if (!doc || !pos) { send(makeResult(id, json::Value::mknull())); return; }

        Word w = wordAt(doc->text, posToOffset(doc->text, jsonInt(pos->find("line")), jsonInt(pos->find("character"))));
        if (!w.ok) { send(makeResult(id, json::Value::mknull())); return; }
        const Sym* sym = resolve(*doc, w.text);
        if (!sym || sym->line <= 0) { send(makeResult(id, json::Value::mknull())); return; }

        json::Value start = json::Value::mkobject();
        start.set("line", json::Value::mkint(sym->line - 1));
        start.set("character", json::Value::mkint(0));
        json::Value end = json::Value::mkobject();
        end.set("line", json::Value::mkint(sym->line - 1));
        end.set("character", json::Value::mkint((int)sym->name.size()));
        json::Value range = json::Value::mkobject();
        range.set("start", std::move(start));
        range.set("end", std::move(end));
        json::Value loc = json::Value::mkobject();
        loc.set("uri", json::Value::mkstr(uri));
        loc.set("range", std::move(range));
        send(makeResult(id, std::move(loc)));
    }

    void handleDocumentSymbol(const json::Value& id, const json::Value& msg) {
        const json::Value* params = msg.find("params");
        std::string uri;
        Document* doc = params ? getDocPublic(*params, uri) : nullptr;
        json::Value arr = json::Value::mkarray();
        if (doc) {
            for (const auto& sp : doc->ast) if (sp) collectSymbols(*sp, arr);
        }
        send(makeResult(id, std::move(arr)));
    }

    // Public-ish accessor used by the handlers above (params carries textDocument.uri).
    Document* getDocPublic(const json::Value& params, std::string& uriOut) {
        return getDoc(params, uriOut);
    }
};

int main() {
    std::ios::sync_with_stdio(false);
    SulfurLSP server;
    return server.run();
}

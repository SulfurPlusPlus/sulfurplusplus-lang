#include "../include/parser.hpp"
#include "../include/error.hpp"
#include "../include/lexer.hpp"
#include <algorithm>

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

Token &Parser::peek(int offset) {
  size_t i = pos_ + offset;
  if (i >= tokens_.size())
    return tokens_.back(); // EOF
  return tokens_[i];
}

const Token &Parser::peek(int offset) const {
  size_t i = pos_ + offset;
  if (i >= tokens_.size())
    return tokens_.back(); // EOF
  return tokens_[i];
}

Token &Parser::advance() {
  if (!isAtEnd())
    pos_++;
  return tokens_[pos_ - 1];
}

bool Parser::isTypeToken(TokenType t) const {
  switch (t) {
    case TokenType::TYPE_INT8:    case TokenType::TYPE_INT16:
    case TokenType::TYPE_INT32:   case TokenType::TYPE_INT64:
    case TokenType::TYPE_UINT8:   case TokenType::TYPE_UINT16:
    case TokenType::TYPE_UINT32:  case TokenType::TYPE_UINT64:
    case TokenType::TYPE_FLOAT32: case TokenType::TYPE_FLOAT64:
    case TokenType::TYPE_BOOL:    case TokenType::TYPE_CHAR:
    case TokenType::TYPE_STR:     case TokenType::TYPE_VOID:
    case TokenType::TYPE_LIST:    case TokenType::TYPE_SET:
    case TokenType::TYPE_DICT:    case TokenType::TYPE_MATRIX:
    case TokenType::PTR:
      return true;
    default:
      return false;
  }
}

bool Parser::checkIdent() const {
  if (isAtEnd())
    return false;
  TokenType t = peek().type;
  return t == TokenType::IDENT || isTypeToken(t);
}

bool Parser::check(TokenType t) const {
  if (isAtEnd())
    return false;
  if (t == TokenType::IDENT)
    return checkIdent();
  return peek().type == t;
}

bool Parser::match(TokenType t) {
  if (check(t)) {
    advance();
    return true;
  }
  return false;
}

bool Parser::match(std::initializer_list<TokenType> types) {
  for (auto t : types) {
    if (check(t)) {
      advance();
      return true;
    }
  }
  return false;
}

Token Parser::expect(TokenType t, const std::string &msg) {
  if (check(t))
    return advance();
  throw ParseError(msg + " (got '" + peek().value + "')", peek().line);
}

bool Parser::isAtEnd() const {
  return pos_ >= tokens_.size() || tokens_[pos_].type == TokenType::EOF_T;
}

std::vector<StmtPtr> Parser::parse() {
  std::vector<StmtPtr> stmts;
  while (!isAtEnd()) {
    stmts.push_back(parseStmt());
  }
  return stmts;
}

// --- parseType
// ----------------------------------------------------------------

std::string Parser::parseType() {
  static const std::vector<TokenType> typeTokens = {
      TokenType::TYPE_INT8,    TokenType::TYPE_INT16,  TokenType::TYPE_INT32,
      TokenType::TYPE_INT64,   TokenType::TYPE_UINT8,  TokenType::TYPE_UINT16,
      TokenType::TYPE_UINT32,  TokenType::TYPE_UINT64, TokenType::TYPE_FLOAT32,
      TokenType::TYPE_FLOAT64, TokenType::TYPE_BOOL,   TokenType::TYPE_CHAR,
      TokenType::TYPE_STR,     TokenType::TYPE_VOID,   TokenType::TYPE_LIST,
      TokenType::TYPE_SET,     TokenType::TYPE_DICT,         TokenType::TYPE_MATRIX,
      TokenType::PTR,
      TokenType::IDENT,
  };

  std::string type;
  bool found = false;
  for (auto tt : typeTokens) {
    if (check(tt)) {
      type = advance().value;
      found = true;
      break;
    }
  }
  if (!found)
    throw ParseError("Expected type", peek().line);

  // Generic: list<int_32>, dict<str, int_32>
  if (match(TokenType::LT)) {
    type += "<";
    type += parseType();
    if (match(TokenType::COMMA)) {
      type += ", ";
      type += parseType();
    }
    expect(TokenType::GT, "Expected '>' after generic type");
    type += ">";
  }

  // Nullable: str?
  if (match(TokenType::QUESTION))
    type += "?";

  return type;
}

// --- parseParamList
// -----------------------------------------------------------

std::vector<std::pair<std::string, std::string>> Parser::parseParamList(
    std::vector<ExprPtr>* outDefaults) {
  std::vector<std::pair<std::string, std::string>> params;
  std::vector<ExprPtr> defaults;
  expect(TokenType::LPAREN, "Expected '(' in parameter list");
  while (!check(TokenType::RPAREN) && !isAtEnd()) {
    std::string name =
        expect(TokenType::IDENT, "Expected parameter name").value;
    std::string type;
    if (match(TokenType::COLON))
      type = parseType();
    ExprPtr def = nullptr;
    if (match(TokenType::ASSIGN))
      def = parseExpr();
    params.push_back({name, type});
    defaults.push_back(std::move(def));
    if (!match(TokenType::COMMA))
      break;
  }
  expect(TokenType::RPAREN, "Expected ')' after parameters");
  if (outDefaults) *outDefaults = std::move(defaults);
  return params;
}

// --- parseStmt
// ----------------------------------------------------------------

StmtPtr Parser::parseStmt() {
  int line = peek().line;


  if (check(TokenType::DYN))
    return parseDynDecl();
  if (check(TokenType::DESTRUCTURE))
    return parseDestructure();
  if (check(TokenType::SEQ))
    return parseFnDecl();
  if (check(TokenType::CLASS))
    return parseClassDecl();
  if (check(TokenType::STRUCT))
    return parseStructDecl();
  if (check(TokenType::INTERFACE))
    return parseInterfaceDecl();
  if (check(TokenType::LBRACE))
    return parseBlock();
  if (check(TokenType::IF))
    return parseIf();
  if (check(TokenType::WHILE))
    return parseWhile();
  if (check(TokenType::FOR))
    return parseFor();
  if (check(TokenType::RETURN))
    return parseReturn();
  if (check(TokenType::THROW))
    return parseThrow();
  if (check(TokenType::IMPORT))
    return parseImport();
  if (check(TokenType::EXPORT))
    return parseExport();
  if (check(TokenType::EXPOSE))
    return parseExpose();
  if (check(TokenType::OVERWRITE))
    return parseOverwrite();
  if (check(TokenType::UNSAFE))
    return parseUnsafe();
  if (check(TokenType::DEFER))
    return parseDefer();
  if (check(TokenType::TRY))
    return parseTryCatch();
  if (check(TokenType::MATCH))
    return parseMatch();

  if (check(TokenType::BREAK)) {
    advance();
    expect(TokenType::SEMICOLON, "Expected ';' after break statement");
    return std::make_shared<Stmt>(BreakStmt{line});
  }
  if (check(TokenType::CONTINUE)) {
    advance();
    expect(TokenType::SEMICOLON, "Expected ';' after continue statement");
    return std::make_shared<Stmt>(ContinueStmt{line});
  }

  // Static declaration: <type> <name> = <expr>; or <type> <name>;
  // Require IDENT after type keyword to avoid false positives (e.g., list[-1] = 99)
  if ((isTypeToken(peek().type) || peek().type == TokenType::PTR) &&
      peek(1).type == TokenType::IDENT)
    return parseStaticDecl();
  // User-defined type declaration: ClassName varName = ...;
  if (peek().type == TokenType::IDENT && peek(1).type == TokenType::IDENT &&
      (peek(2).type == TokenType::ASSIGN || peek(2).type == TokenType::COLON ||
       peek(2).type == TokenType::SEMICOLON))
    return parseStaticDecl();

  return parseExprStmt();
}

StmtPtr Parser::parseStaticDecl() {
  int line = peek().line;
  // Optional `static` storage modifier (class-scoped member).
  bool isStatic = false;
  if (peek().value == "static") {
    advance();
    isStatic = true;
  }
  (void)isStatic;
  std::string type = parseType();  // consumes the type token
  std::string name = expect(TokenType::IDENT, "Expected variable name after type").value;
  ExprPtr init;
  if (match(TokenType::ASSIGN))
    init = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after variable declaration");
  return std::make_shared<Stmt>(
      VarDeclStmt{"static", name, type, std::move(init), line});
}

StmtPtr Parser::parseDynDecl() {
  int line = peek().line;
  advance(); // consume 'dyn'

  // Destructuring: dyn [a, b, c] = expr;  or  dyn {key, val} = expr;
  if (check(TokenType::LBRACKET) || check(TokenType::LBRACE))
    return parseDestructurePattern("dyn", line);

  std::string name = expect(TokenType::IDENT, "Expected variable name after 'dyn'").value;
  ExprPtr init;
  if (match(TokenType::ASSIGN))
    init = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after variable declaration");
  return std::make_shared<Stmt>(
      VarDeclStmt{"dyn", name, "", std::move(init), line});
}

StmtPtr Parser::parseDestructure() {
  int line = peek().line;
  advance(); // consume 'destructure'
  return parseDestructurePattern("destructure", line);
}

StmtPtr Parser::parseDestructurePattern(const std::string& keyword, int line) {
  std::vector<DestructureBinding> bindings;
  bool isList = false;

  if (check(TokenType::LBRACKET)) {
    isList = true;
    advance(); // consume '['
    while (!check(TokenType::RBRACKET) && !isAtEnd()) {
      std::string name = expect(TokenType::IDENT,
          "Expected variable name in destructuring pattern").value;
      ExprPtr def = nullptr;
      if (match(TokenType::ASSIGN))
        def = parseExpr();
      bindings.push_back({name, "", std::move(def)});
      if (!match(TokenType::COMMA))
        break;
    }
    expect(TokenType::RBRACKET, "Expected ']' to close destructuring pattern");
  } else if (check(TokenType::LBRACE)) {
    isList = false;
    advance(); // consume '{'
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
      std::string key = expect(TokenType::IDENT,
          "Expected key in dict destructuring pattern").value;
      std::string name = key;
      if (match(TokenType::COLON))
        name = expect(TokenType::IDENT,
            "Expected variable name after ':'").value;
      ExprPtr def = nullptr;
      if (match(TokenType::ASSIGN))
        def = parseExpr();
      bindings.push_back({name, key, std::move(def)});
      if (!match(TokenType::COMMA))
        break;
    }
    expect(TokenType::RBRACE, "Expected '}' to close destructuring pattern");
  } else {
    throw ParseError("Expected '[' or '{' in destructuring declaration", peek().line);
  }

  expect(TokenType::ASSIGN, "Expected '=' after destructuring pattern");
  ExprPtr init = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after destructuring declaration");

  return std::make_shared<Stmt>(
      DestructureStmt{keyword, isList, std::move(bindings), std::move(init), line});
}

StmtPtr Parser::parseFnDecl(bool isMethod) {
  int line = peek().line;
  advance(); // consume 'seq'

  std::string name;
  if (check(TokenType::TILDE)) {
    // Destructor: seq ~ClassName()
    advance(); // consume '~'
    name = "~" + expect(TokenType::IDENT, "Expected destructor name after '~'").value;
  } else if (check(TokenType::IDENT))
    name = advance().value;
  std::vector<ExprPtr> paramDefaults;
  auto params = parseParamList(&paramDefaults);

  std::string retType;
  if (match(TokenType::COLON) || match(TokenType::ARROW))
    retType = parseType();
  else if (check(TokenType::IDENT) && peek().value == "->") {
    advance();
    retType = parseType();
  }

  auto body = parseBlock();
  return std::make_shared<Stmt>(
      FnDeclStmt{name, params, std::move(paramDefaults), retType, std::move(body),
                 isMethod, false, "", line});
}

StmtPtr Parser::parseClassDecl() {
  int line = peek().line;
  advance(); // 'class'
  std::string name = expect(TokenType::IDENT, "Expected class name").value;

  // `class Derived : Base` or `class Impl : Shape` or `class X : A, B`.
  // The list is kept as written; the interpreter splits it into superclass +
  // interfaces by checking which names resolve to a class definition.
  std::vector<std::string> heritage;
  if (match(TokenType::COLON)) {
    do {
      heritage.push_back(
          expect(TokenType::IDENT, "Expected base class or interface name").value);
    } while (match(TokenType::COMMA));
  }

  expect(TokenType::LBRACE, "Expected '{' in class body");
  std::vector<StmtPtr> members;
  std::vector<LifecycleHook> lifecycle;
  // Constructor order is declared *before* the methods it refers to, so the
  // hooks are collected during the scan and attached to methods afterwards.

  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    if (check(TokenType::SEQ)) {
      members.push_back(parseFnDecl(true));
      continue;
    }
    // Lifecycle hook: +N>method;  or  ~N>method;
    if ((check(TokenType::PLUS) || check(TokenType::TILDE)) &&
        peek(1).type == TokenType::INT_LIT && peek(2).type == TokenType::GT) {
      int hookLine = peek().line;
      bool isDtor = check(TokenType::TILDE);
      advance(); // '+' or '~'
      int order = 0;
      try { order = std::stoi(peek().value); } catch (...) {}
      advance(); // digit
      expect(TokenType::GT, "Expected '>' in lifecycle declaration");
      std::string hookName = expect(TokenType::IDENT, "Expected method name").value;
      expect(TokenType::SEMICOLON, "Expected ';' after lifecycle declaration");
      lifecycle.push_back(LifecycleHook{hookName, order, isDtor, hookLine});
      continue;
    }
    // Explicitly typed class member: `str name;`, `int_64 age = 0;`, `static ...`
    // Must come before the bare-identifier branch below because check(IDENT) also
    // matches type keywords (it accepts anything checkIdent() accepts).
    {
      size_t offset = peek().value == "static" ? 1 : 0;
      if ((isTypeToken(peek(offset).type) || peek(offset).type == TokenType::PTR) &&
          peek(offset + 1).type == TokenType::IDENT) {
        members.push_back(parseStaticDecl());
        continue;
      }
    }
    // Dynamic class member: dyn name = value;
    if (check(TokenType::DYN)) {
      members.push_back(parseDynDecl());
      continue;
    }
    // Untyped field, optionally with a type annotation: `name;` or `name: type;`
    if (peek().type == TokenType::IDENT) {
      int fieldLine = peek().line;
      std::string fieldName = advance().value;
      std::string fieldType;
      if (match(TokenType::COLON))
        fieldType = parseType();
      ExprPtr init;
      if (match(TokenType::ASSIGN))
        init = parseExpr();
      expect(TokenType::SEMICOLON, "Expected ';' after field declaration");
      members.push_back(std::make_shared<Stmt>(
          VarDeclStmt{"static", fieldName, fieldType, std::move(init), fieldLine}));
      continue;
    }
    // Skip unknown tokens
    advance();
  }
  expect(TokenType::RBRACE, "Expected '}' after class body");

  ClassDeclStmt decl;
  decl.name = name;
  // First heritage entry that is not a known interface becomes the superclass;
  // the interpreter makes the final call, this is just the common case.
  decl.superClass = heritage.empty() ? "" : heritage.front();
  for (size_t i = 1; i < heritage.size(); ++i)
    decl.interfaces.push_back(heritage[i]);
  decl.lifecycle = std::move(lifecycle);
  decl.members = std::move(members);
  decl.line = line;
  return std::make_shared<Stmt>(std::move(decl));
}

StmtPtr Parser::parseStructDecl() {
  int line = peek().line;
  advance(); // 'struct'
  std::string name = expect(TokenType::IDENT, "Expected struct name").value;
  expect(TokenType::LBRACE, "Expected '{' in struct body");

  std::vector<std::pair<std::string, std::string>> fields;
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    std::string fname = expect(TokenType::IDENT, "Expected field name").value;
    expect(TokenType::COLON, "Expected ':' after field name");
    std::string ftype = parseType();
    fields.push_back({fname, ftype});
    match(TokenType::COMMA);
    expect(TokenType::SEMICOLON, "Expected ';' after struct field declaration");
  }
  expect(TokenType::RBRACE, "Expected '}' after struct body");
  return std::make_shared<Stmt>(StructDeclStmt{name, fields, line});
}

StmtPtr Parser::parseInterfaceDecl() {
  int line = peek().line;
  advance(); // 'interface'
  std::string name = expect(TokenType::IDENT, "Expected interface name").value;
  expect(TokenType::LBRACE, "Expected '{' in interface body");

  InterfaceDeclStmt iface;
  iface.name = name;
  iface.line = line;

  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    if (check(TokenType::SEQ)) {
      advance();
      std::string mname =
          expect(TokenType::IDENT, "Expected method name").value;
      std::vector<ExprPtr> paramDefaults;
      auto params = parseParamList(&paramDefaults);
      std::string retType;
      if (match(TokenType::COLON))
        retType = parseType();
      expect(TokenType::SEMICOLON, "Expected ';' after interface method declaration");
      iface.methods.push_back(
          FnDeclStmt{mname, params, std::move(paramDefaults), retType, nullptr, true, false, "", line});
      continue;
    }
    advance();
  }
  expect(TokenType::RBRACE, "Expected '}' after interface body");
  return std::make_shared<Stmt>(std::move(iface));
}

StmtPtr Parser::parseBlock() {
  int line = peek().line;
  expect(TokenType::LBRACE, "Expected '{'");
  std::vector<StmtPtr> stmts;
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    stmts.push_back(parseStmt());
  }
  expect(TokenType::RBRACE, "Expected '}'");
  return std::make_shared<Stmt>(BlockStmt{std::move(stmts), line});
}

// Parse a block used as a match case body. Allows a single trailing
// expression (without a semicolon) to serve as the case's value, e.g. { "one" }.
StmtPtr Parser::parseMatchBody() {
  int line = peek().line;
  expect(TokenType::LBRACE, "Expected '{'");
  std::vector<StmtPtr> stmts;
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    if (!check(TokenType::SEMICOLON)) {
      TokenType t = peek().type;
      bool looksLikeExpr = (t == TokenType::INT_LIT || t == TokenType::FLOAT_LIT ||
          t == TokenType::STRING_LIT || t == TokenType::CHAR_LIT ||
          t == TokenType::TRUE_KW || t == TokenType::FALSE_KW ||
          t == TokenType::NULL_KW || t == TokenType::IDENT ||
          t == TokenType::THIS_KW || t == TokenType::LPAREN ||
          t == TokenType::LBRACKET || t == TokenType::MINUS ||
          t == TokenType::BANG || t == TokenType::NEW ||
          t == TokenType::DELETE || t == TokenType::MATCH ||
          isTypeToken(t) || t == TokenType::PTR);
      TokenType t1 = peek(1).type;
      if (looksLikeExpr && (t1 == TokenType::RBRACE || t1 == TokenType::COMMA)) {
        int exprLine = peek().line;
        auto expr = parseExpr();
        stmts.push_back(std::make_shared<Stmt>(ExprStmt{std::move(expr), exprLine}));
        break;
      }
    }
    stmts.push_back(parseStmt());
  }
  expect(TokenType::RBRACE, "Expected '}'");
  return std::make_shared<Stmt>(BlockStmt{std::move(stmts), line});
}

StmtPtr Parser::parseIf() {
  int line = peek().line;
  advance(); // 'if'
  expect(TokenType::LPAREN, "Expected '(' after 'if'");
  auto cond = parseExpr();
  expect(TokenType::RPAREN, "Expected ')' after if condition");
  auto then = parseBlock();
  StmtPtr els;
  if (match(TokenType::ELSE)) {
    if (check(TokenType::IF))
      els = parseIf();
    else
      els = parseBlock();
  }
  return std::make_shared<Stmt>(
      IfStmt{std::move(cond), std::move(then), std::move(els), line});
}

StmtPtr Parser::parseWhile() {
  int line = peek().line;
  advance(); // 'while'
  expect(TokenType::LPAREN, "Expected '(' after 'while'");
  auto cond = parseExpr();
  expect(TokenType::RPAREN, "Expected ')' after while condition");
  auto body = parseBlock();
  return std::make_shared<Stmt>(
      WhileStmt{std::move(cond), std::move(body), line});
}

StmtPtr Parser::parseFor() {
  int line = peek().line;
  advance(); // 'for'
  expect(TokenType::LPAREN, "Expected '(' after 'for'");

  // Check for-in syntax: IDENT 'in'
  if (check(TokenType::IDENT) && pos_ + 1 < tokens_.size() && tokens_[pos_ + 1].type == TokenType::IN) {
    std::string var = advance().value;
    advance(); // 'in'
    auto iterable = parseExpr();
    expect(TokenType::RPAREN, "Expected ')' after for iterable");
    auto body = parseBlock();
    return std::make_shared<Stmt>(
        ForStmt{var, std::move(iterable), std::move(body), line});
  }

  // C-style for: for (init; cond; post)
  StmtPtr init = nullptr;
  if (!check(TokenType::SEMICOLON)) {
     if (check(TokenType::DYN)) {
      init = parseDynDecl();
    } else if ((isTypeToken(peek().type) || peek().type == TokenType::PTR) &&
               peek(1).type == TokenType::IDENT) {
      init = parseStaticDecl();
    } else if (peek().type == TokenType::IDENT && peek(1).type == TokenType::IDENT &&
               peek(2).type == TokenType::ASSIGN) {
      init = parseStaticDecl();
    } else {
      init = parseExprStmt();
    }
  } else {
    advance(); // consume ';'
  }

  ExprPtr cond = nullptr;
  if (!check(TokenType::SEMICOLON)) {
    cond = parseExpr();
  }
  expect(TokenType::SEMICOLON, "Expected ';' after for loop condition");

  ExprPtr post = nullptr;
  if (!check(TokenType::RPAREN)) {
    post = parseExpr();
  }
  expect(TokenType::RPAREN, "Expected ')' after for loop clauses");

  auto body = parseBlock();
  return std::make_shared<Stmt>(
      ForCStyleStmt{std::move(init), std::move(cond), std::move(post), std::move(body), line});
}

StmtPtr Parser::parseReturn() {
  int line = peek().line;
  advance(); // 'return'
  ExprPtr val;
  if (!check(TokenType::SEMICOLON) && !check(TokenType::RBRACE) && !isAtEnd())
    val = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after return statement");
  return std::make_shared<Stmt>(ReturnStmt{std::move(val), line});
}

StmtPtr Parser::parseThrow() {
  int line = peek().line;
  advance(); // 'throw'
  auto val = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after throw statement");
  return std::make_shared<Stmt>(ThrowStmt{std::move(val), line});
}



StmtPtr Parser::parseImport() {
  int line = peek().line;
  advance(); // 'import'

  std::string pkg;
  while (!check(TokenType::AS) && !check(TokenType::SEMICOLON) &&
         !isAtEnd() && !check(TokenType::MINUS)) {
    pkg += advance().value;
  }

  std::string alias;
  if (match(TokenType::AS)) {
    if (!isAtEnd() && peek().type != TokenType::SEMICOLON && !peek().value.empty()) {
      alias = advance().value;
    } else {
      alias = expect(TokenType::IDENT, "Expected alias").value;
    }
  }

  std::vector<std::string> flags;
  // --use=[FLAG1, FLAG2]
  while (check(TokenType::MINUS) && peek(1).value == "-") {
    advance();
    advance(); // --
    if (peek().value == "use") {
      advance();
      if (match(TokenType::ASSIGN)) {
        expect(TokenType::LBRACKET, "Expected '[' after --use=");
        while (!check(TokenType::RBRACKET) && !isAtEnd()) {
          if (check(TokenType::IDENT))
            flags.push_back(advance().value);
          match(TokenType::COMMA);
        }
        expect(TokenType::RBRACKET, "Expected ']' after flags");
      }
    }
  }

  expect(TokenType::SEMICOLON, "Expected ';' after import statement");
  return std::make_shared<Stmt>(ImportStmt{pkg, alias, flags, line});
}

StmtPtr Parser::parseExport() {
  int line = peek().line;
  advance(); // 'export'
  
  expect(TokenType::THIS_KW, "Expected 'this' after 'export'");
  expect(TokenType::AS, "Expected 'as' after 'this'");
  
  std::string alias;
  while (!check(TokenType::SEMICOLON) && !isAtEnd()) {
    alias += advance().value;
  }
  
  expect(TokenType::SEMICOLON, "Expected ';' after export statement");
  return std::make_shared<Stmt>(ExportStmt{alias, line});
}

StmtPtr Parser::parseExpose() {
  int line = peek().line;
  advance(); // 'expose'
  
  std::string name = expect(TokenType::STRING_LIT, "Expected string literal after 'expose'").value;
  expect(TokenType::AS, "Expected 'as' after expose name");
  std::string alias;
  if (!isAtEnd() && peek().type != TokenType::SEMICOLON && !peek().value.empty()) {
    alias = advance().value;
  } else {
    alias = expect(TokenType::IDENT, "Expected alias identifier").value;
  }
  
  expect(TokenType::SEMICOLON, "Expected ';' after expose statement");
  return std::make_shared<Stmt>(ExposeStmt{name, alias, line});
}

StmtPtr Parser::parseOverwrite() {
  int line = peek().line;
  advance(); // 'overwrite'
  
  std::string target;
  while (!isAtEnd()) {
    if (check(TokenType::IDENT) && peek().value == "with") {
      advance(); // consume 'with'
      break;
    }
    if (check(TokenType::ASSIGN)) {
      advance(); // consume '='
      break;
    }
    target += advance().value;
  }
  
  auto value = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after overwrite statement");
  return std::make_shared<Stmt>(OverwriteStmt{target, std::move(value), line});
}
StmtPtr Parser::parseUnsafe() {
  int line = peek().line;
  advance();
  auto body = parseBlock();
  return std::make_shared<Stmt>(UnsafeStmt{std::move(body), line});
}

StmtPtr Parser::parseDefer() {
  int line = peek().line;
  advance();
  auto body = parseBlock();
  return std::make_shared<Stmt>(DeferStmt{std::move(body), line});
}

StmtPtr Parser::parseTryCatch() {
  int line = peek().line;
  advance(); // consume 'try'
  auto tryBody = parseBlock();

  std::string catchVar = "e";
  StmtPtr catchBody;
  if (check(TokenType::CATCH)) {
    advance(); // consume 'catch'
    expect(TokenType::LPAREN, "Expected '(' after 'catch'");
    catchVar = expect(TokenType::IDENT, "Expected catch variable name").value;
    expect(TokenType::RPAREN, "Expected ')' after catch variable");
    catchBody = parseBlock();
  }

  StmtPtr finallyBody;
  // check for optional 'finally' (parsed as IDENT since it's not a keyword yet)
  if (check(TokenType::IDENT) && peek().value == "finally") {
    advance();
    finallyBody = parseBlock();
  }

  return std::make_shared<Stmt>(TryCatchStmt{
      std::move(tryBody), catchVar, std::move(catchBody),
      std::move(finallyBody), line});
}

StmtPtr Parser::parseMatch() {
  int line = peek().line;
  advance(); // consume 'match'
  expect(TokenType::LPAREN, "Expected '(' after 'match'");
  auto value = parseExpr();
  expect(TokenType::RPAREN, "Expected ')' after match value");
  expect(TokenType::LBRACE, "Expected '{' to start match cases");

  std::vector<MatchCase> cases;
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    int caseLine = peek().line;
    std::vector<ExprPtr> patterns;
    
    while (true) {
      ExprPtr pattern;
      // '_' is wildcard/default case
      if (check(TokenType::IDENT) && peek().value == "_") {
        advance();
        pattern = nullptr; // null pattern = default
      }
      // Type guard: int n, str s, float_64 f, etc.
      else if (isTypeToken(peek().type) && peek(1).type == TokenType::IDENT) {
        std::string typeName = advance().value;
        std::string varName = expect(TokenType::IDENT, "Expected variable name after type in match pattern").value;
        pattern = std::make_unique<Expr>(TypeGuardExpr{typeName, varName, caseLine});
      }
      else {
        pattern = parseExpr();
        // Check for range pattern: a..b
        if (check(TokenType::RANGE)) {
          advance(); // consume '..'
          auto end = parseExpr();
          pattern = std::make_unique<Expr>(RangeExpr{std::move(pattern), std::move(end), true, caseLine});
        }
      }
      patterns.push_back(std::move(pattern));
      
      if (!match(TokenType::COMMA))
        break;
    }
    
    expect(TokenType::FAT_ARROW, "Expected '=>' after match pattern");
    auto body = parseMatchBody();
    cases.push_back(MatchCase{std::move(patterns), std::move(body), caseLine});
    match(TokenType::COMMA); // optional separator between cases
  }
  expect(TokenType::RBRACE, "Expected '}' to end match cases");
  return std::make_shared<Stmt>(
      MatchStmt{std::move(value), std::move(cases), line});
}

ExprPtr Parser::parseMatchExpr() {
  int line = peek().line;
  advance(); // consume 'match'
  expect(TokenType::LPAREN, "Expected '(' after 'match'");
  auto value = parseExpr();
  expect(TokenType::RPAREN, "Expected ')' after match value");
  expect(TokenType::LBRACE, "Expected '{' to start match cases");

  std::vector<MatchCase> cases;
  while (!check(TokenType::RBRACE) && !isAtEnd()) {
    int caseLine = peek().line;
    std::vector<ExprPtr> patterns;
    
    while (true) {
      ExprPtr pattern;
      // '_' is wildcard/default case
      if (check(TokenType::IDENT) && peek().value == "_") {
        advance();
        pattern = nullptr; // null pattern = default
      }
      // Type guard: int n, str s, float_64 f, etc.
      else if (isTypeToken(peek().type) && peek(1).type == TokenType::IDENT) {
        std::string typeName = advance().value;
        std::string varName = expect(TokenType::IDENT, "Expected variable name after type in match pattern").value;
        pattern = std::make_unique<Expr>(TypeGuardExpr{typeName, varName, caseLine});
      }
      else {
        pattern = parseExpr();
        // Check for range pattern: a..b
        if (check(TokenType::RANGE)) {
          advance(); // consume '..'
          auto end = parseExpr();
          pattern = std::make_unique<Expr>(RangeExpr{std::move(pattern), std::move(end), true, caseLine});
        }
      }
      patterns.push_back(std::move(pattern));
      
      if (!match(TokenType::COMMA))
        break;
    }
    
    expect(TokenType::FAT_ARROW, "Expected '=>' after match pattern");
    auto body = parseMatchBody();
    cases.push_back(MatchCase{std::move(patterns), std::move(body), caseLine});
    match(TokenType::COMMA); // optional separator between cases
  }
  expect(TokenType::RBRACE, "Expected '}' to end match cases");
  return std::make_unique<Expr>(MatchExpr{std::move(value), std::move(cases), line});
}

StmtPtr Parser::parseExprStmt() {
  int line = peek().line;

  // Check for stream-out: expr << expr
  // We parse as a normal expression and handle << at expression level,
  // but Terminal.Out << "..." is a special stream statement
  auto expr = parseExpr();
  expect(TokenType::SEMICOLON, "Expected ';' after expression statement");
  return std::make_shared<Stmt>(ExprStmt{std::move(expr), line});
}

// --- Expressions -------------------------------------------------------------

ExprPtr Parser::parseExpr() { return parseAssign(); }

ExprPtr Parser::parseAssign() {
  int line = peek().line;
  auto left = parseTernary();

  if (check(TokenType::ASSIGN) || check(TokenType::PLUS_ASSIGN) ||
      check(TokenType::MINUS_ASSIGN) || check(TokenType::STAR_ASSIGN) ||
      check(TokenType::SLASH_ASSIGN)) {
    std::string op = advance().value;
    auto right = parseAssign();
    return std::make_unique<Expr>(
        AssignExpr{std::move(left), op, std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseTernary() {
  int line = peek().line;
  auto cond = parseNullCoal();
  if (match(TokenType::QUESTION)) {
    auto then = parseExpr();
    expect(TokenType::COLON, "Expected ':' in ternary expression");
    auto els = parseExpr();
    return std::make_unique<Expr>(
        TernaryExpr{std::move(cond), std::move(then), std::move(els), line});
  }
  return cond;
}

ExprPtr Parser::parseNullCoal() {
  int line = peek().line;
  auto left = parseOr();
  while (check(TokenType::NULL_COAL)) {
    advance();
    auto right = parseOr();
    left = std::make_unique<Expr>(
        NullCoalExpr{std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseOr() {
  int line = peek().line;
  auto left = parseAnd();
  while (check(TokenType::OR)) {
    std::string op = advance().value;
    auto right = parseAnd();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseAnd() {
  int line = peek().line;
  auto left = parseBitwiseOr();
  while (check(TokenType::AND)) {
    std::string op = advance().value;
    auto right = parseBitwiseOr();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseBitwiseOr() {
  int line = peek().line;
  auto left = parseBitwiseXor();
  while (check(TokenType::BIT_OR)) {
    std::string op = advance().value;
    auto right = parseBitwiseXor();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseBitwiseXor() {
  int line = peek().line;
  auto left = parseBitwiseAnd();
  while (check(TokenType::BIT_XOR)) {
    std::string op = advance().value;
    auto right = parseBitwiseAnd();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseBitwiseAnd() {
  int line = peek().line;
  auto left = parseEquality();
  while (check(TokenType::BIT_AND)) {
    std::string op = advance().value;
    auto right = parseEquality();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseEquality() {
  int line = peek().line;
  auto left = parseComparison();
  while (check(TokenType::EQ) || check(TokenType::NEQ)) {
    std::string op = advance().value;
    auto right = parseComparison();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseComparison() {
  int line = peek().line;
  auto left = parseShift();
  while (check(TokenType::LT) || check(TokenType::GT) ||
         check(TokenType::LTE) || check(TokenType::GTE)) {
    std::string op = advance().value;
    auto right = parseShift();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseAddSub() {
  int line = peek().line;
  auto left = parseMulDiv();
  while (check(TokenType::PLUS) || check(TokenType::MINUS)) {
    std::string op = advance().value;
    auto right = parseMulDiv();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseShift() {
  int line = peek().line;
  auto left = parseAddSub();
  while (check(TokenType::LSHIFT_OUT) || check(TokenType::RSHIFT_IN)) {
    std::string op = advance().value;
    auto right = parseAddSub();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseMulDiv() {
  int line = peek().line;
  auto left = parseUnary();
  while (check(TokenType::STAR) || check(TokenType::SLASH) ||
         check(TokenType::PERCENT) || check(TokenType::POWER)) {
    std::string op = advance().value;
    auto right = parseUnary();
    left = std::make_unique<Expr>(
        BinaryExpr{op, std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parseUnary() {
  int line = peek().line;
  if (check(TokenType::BANG) || check(TokenType::MINUS) ||
      check(TokenType::TILDE)) {
    std::string op = advance().value;
    auto operand = parseUnary();
    return std::make_unique<Expr>(UnaryExpr{op, std::move(operand), line});
  }
  if (check(TokenType::BIT_AND)) {
    advance();
    auto operand = parseUnary();
    return std::make_unique<Expr>(AddrOfExpr{std::move(operand), line});
  }
  if (check(TokenType::STAR)) {
    advance();
    auto operand = parseUnary();
    return std::make_unique<Expr>(DerefExpr{std::move(operand), line});
  }
  return parsePipeline();
}

ExprPtr Parser::parsePipeline() {
  int line = peek().line;
  auto left = parsePostfix();
  while (check(TokenType::ARROW)) {
    advance();
    // Right side: a function call or identifier to call
    auto right = parsePostfix();
    left = std::make_unique<Expr>(
        PipelineExpr{std::move(left), std::move(right), line});
  }
  return left;
}

ExprPtr Parser::parsePostfix() {
  int line = peek().line;

  // `delete` takes a full postfix expression as its operand, so the
  // index/member/call suffixes bind *inside* the delete: `delete L[0]`
  // destroys the element `L[0]`, it is not `(delete L)[0]`. Recursing into
  // parsePostfix keeps every suffix attached to the operand.
  if (check(TokenType::DELETE)) {
    advance(); // consume 'delete'
    if (isAtEnd() || check(TokenType::SEMICOLON) || check(TokenType::RBRACE) ||
        check(TokenType::RPAREN) || check(TokenType::COMMA) ||
        check(TokenType::RBRACKET))
      throw ParseError("Expected expression after 'delete' (got '" +
                           (isAtEnd() ? std::string("end of file") : peek().value) + "')",
                       line);
    auto operand = parsePostfix();
    return std::make_unique<Expr>(DeleteExpr{std::move(operand), line});
  }

  auto expr = parsePrimary();

  while (true) {
    if (check(TokenType::DOT) || check(TokenType::OPT_CHAIN) || check(TokenType::DOUBLE_COLON) || check(TokenType::ARROW)) {
      TokenType opType = peek().type;
      bool safe = (opType == TokenType::OPT_CHAIN);
      std::string opStr = ".";
      if (opType == TokenType::DOUBLE_COLON) opStr = "::";
      else if (opType == TokenType::ARROW) opStr = "->";
      else if (opType == TokenType::OPT_CHAIN) opStr = "?.";

      advance();
      std::string member;
      if (!isAtEnd() && peek().type != TokenType::LPAREN && peek().type != TokenType::RPAREN &&
          peek().type != TokenType::LBRACKET && peek().type != TokenType::RBRACKET &&
          peek().type != TokenType::LBRACE && peek().type != TokenType::RBRACE &&
          peek().type != TokenType::SEMICOLON && peek().type != TokenType::COMMA &&
          peek().type != TokenType::DOT && !peek().value.empty()) {
        member = advance().value;
      } else {
        throw ParseError("Expected member name (got '" + peek().value + "')", peek().line);
      }
      // If followed by (, it's a method call
      if (check(TokenType::LPAREN)) {
        advance();
        std::vector<ExprPtr> args;
        std::vector<std::pair<std::string, ExprPtr>> namedArgs;
        bool seenNamed = false;
        while (!check(TokenType::RPAREN) && !isAtEnd()) {
          if (peek().type == TokenType::IDENT && peek(1).type == TokenType::COLON) {
            seenNamed = true;
            std::string n = advance().value;
            advance(); // consume COLON
            namedArgs.push_back({n, parseExpr()});
          } else {
            if (seenNamed)
              throw ParseError("Positional argument follows named argument", peek().line);
            args.push_back(parseExpr());
          }
          if (!match(TokenType::COMMA))
            break;
        }
        expect(TokenType::RPAREN, "Expected ')' after arguments");
        // Build as CallExpr on MemberExpr
        auto mem = std::make_unique<Expr>(
            MemberExpr{std::move(expr), member, safe, opStr, line});
        expr = std::make_unique<Expr>(
            CallExpr{std::move(mem), std::move(args), std::move(namedArgs), line});
      } else {
        expr = std::make_unique<Expr>(
            MemberExpr{std::move(expr), member, safe, opStr, line});
      }
    } else if (check(TokenType::LBRACKET)) {
      advance();
      auto idx = parseExpr();
      expect(TokenType::RBRACKET, "Expected ']'");
      expr = std::make_unique<Expr>(
          IndexExpr{std::move(expr), std::move(idx), line});
    } else if (check(TokenType::LPAREN)) {
      advance();
      std::vector<ExprPtr> args;
      std::vector<std::pair<std::string, ExprPtr>> namedArgs;
      bool seenNamed = false;
      while (!check(TokenType::RPAREN) && !isAtEnd()) {
        if (peek().type == TokenType::IDENT && peek(1).type == TokenType::COLON) {
          seenNamed = true;
          std::string n = advance().value;
          advance(); // consume COLON
          namedArgs.push_back({n, parseExpr()});
        } else {
          if (seenNamed)
            throw ParseError("Positional argument follows named argument", peek().line);
          args.push_back(parseExpr());
        }
        if (!match(TokenType::COMMA))
          break;
      }
      expect(TokenType::RPAREN, "Expected ')' after arguments");
      expr = std::make_unique<Expr>(
          CallExpr{std::move(expr), std::move(args), std::move(namedArgs), line});
    } else if (check(TokenType::LBRACE) && peek(1).type == TokenType::RBRACE &&
               (std::holds_alternative<IdentExpr>(expr->data) ||
                std::holds_alternative<MemberExpr>(expr->data))) {
      // Empty struct literal: `Point {}`. A field-less literal is valid and
      // every declared field starts out null, matching `evalStructLit`. Only a
      // type reference (plain or dotted: `mod.Point {}`) may be followed by an
      // empty `{}` here, so an empty block after an arbitrary expression is
      // never swallowed as a literal.
      advance(); // '{'
      advance(); // '}'
      expr = std::make_unique<Expr>(StructLitExpr{
          std::move(expr), std::vector<std::pair<std::string, ExprPtr>>{}, line});
    } else if (check(TokenType::LBRACE) &&
               (peek(1).type == TokenType::IDENT || isTypeToken(peek(1).type)) &&
               peek(2).type == TokenType::COLON) {
      // Struct literal: `Point { x: 10, y: 20 }`. Guarded on `ident :` so an
      // ordinary `{ ... }` block after an expression is never consumed here.
      advance(); // '{'
      std::vector<std::pair<std::string, ExprPtr>> fields;
      while (!check(TokenType::RBRACE) && !isAtEnd()) {
        int fieldLine = peek().line;
        if (peek().type != TokenType::IDENT && !isTypeToken(peek().type))
          throw ParseError(
              "Expected field name in struct literal (got '" + peek().value + "')",
              fieldLine);
        std::string fname = advance().value;
        for (const auto &seen : fields)
          if (seen.first == fname)
            throw ParseError("Duplicate field '" + fname + "' in struct literal", fieldLine);
        expect(TokenType::COLON, "Expected ':' after field name in struct literal");
        fields.push_back({fname, parseExpr()});
        if (!match(TokenType::COMMA))
          break;
      }
      expect(TokenType::RBRACE, "Expected '}' after struct literal");
      expr = std::make_unique<Expr>(
          StructLitExpr{std::move(expr), std::move(fields), line});
    } else if (check(TokenType::LBRACE) &&
               (peek(1).type == TokenType::IDENT || isTypeToken(peek(1).type)) &&
               (std::holds_alternative<IdentExpr>(expr->data) ||
                std::holds_alternative<MemberExpr>(expr->data))) {
      // A field name was started but no ':' followed. Report it as a malformed
      // struct literal instead of letting the '}' escape to the statement
      // parser, which used to produce "Expected ';' after variable declaration".
      throw ParseError(
          "Expected ':' after field name '" + peek(1).value + "' in struct literal",
          peek(1).line);
    } else {
      break;
    }
  }

  return expr;
}

ExprPtr Parser::parsePrimary() {
  int line = peek().line;

  if (check(TokenType::SEQ)) {
    advance(); // consume 'seq'
    std::string name;
    if (check(TokenType::IDENT)) {
      name = advance().value;
    }
    std::vector<ExprPtr> paramDefaults;
    auto params = parseParamList(&paramDefaults);
    std::string retType;
    if (match(TokenType::COLON)) {
      retType = parseType();
    } else if (check(TokenType::IDENT) && peek().value == "->") {
      advance();
      retType = parseType();
    }
    auto body = parseBlock();
    return std::make_unique<Expr>(LambdaExpr{std::move(params), std::move(paramDefaults), std::move(retType), std::move(body), line});
  }

  if (check(TokenType::MATCH)) {
    return parseMatchExpr();
  }

  if (check(TokenType::INT_LIT)) {
    std::string valStr = advance().value;
    try {
      auto val = std::stoll(valStr, nullptr, 0);
      return std::make_unique<Expr>(IntLitExpr{val, line});
    } catch (...) {
      throw ParseError("Invalid integer literal: '" + valStr + "'", line);
    }
  }
  if (check(TokenType::FLOAT_LIT)) {
    std::string valStr = advance().value;
    try {
      auto val = std::stod(valStr);
      return std::make_unique<Expr>(FloatLitExpr{val, line});
    } catch (...) {
      throw ParseError("Invalid float literal: '" + valStr + "'", line);
    }
  }
  if (check(TokenType::TRUE_KW)) {
    advance();
    return std::make_unique<Expr>(BoolLitExpr{true, line});
  }
  if (check(TokenType::FALSE_KW)) {
    advance();
    return std::make_unique<Expr>(BoolLitExpr{false, line});
  }
  if (check(TokenType::NULL_KW)) {
    advance();
    return std::make_unique<Expr>(NullLitExpr{line});
  }
  if (check(TokenType::STRING_LIT)) {
    auto val = advance().value;
    return std::make_unique<Expr>(StringLitExpr{val, line});
  }
  if (check(TokenType::CHAR_LIT)) {
    auto val = advance().value;
    return std::make_unique<Expr>(CharLitExpr{val[0], line});
  }
  if (check(TokenType::PSSTRING_LIT)) {
    auto raw = advance().value;
    return parsePSString(raw, line);
  }

  // new ClassName(args) or new mod.ClassName(args)
  if (check(TokenType::NEW)) {
    advance();
    std::string className =
        expect(TokenType::IDENT, "Expected class name").value;
    while (match(TokenType::DOT) || match(TokenType::DOUBLE_COLON)) {
      className += "." + expect(TokenType::IDENT, "Expected identifier after '.'").value;
    }
    expect(TokenType::LPAREN, "Expected '(' after class name");
    std::vector<ExprPtr> args;
    std::vector<std::pair<std::string, ExprPtr>> namedArgs;
    bool seenNamed = false;
    while (!check(TokenType::RPAREN) && !isAtEnd()) {
      if (peek().type == TokenType::IDENT && peek(1).type == TokenType::COLON) {
        seenNamed = true;
        std::string n = advance().value;
        advance(); // consume COLON
        namedArgs.push_back({n, parseExpr()});
      } else {
        if (seenNamed)
          throw ParseError("Positional argument follows named argument", peek().line);
        args.push_back(parseExpr());
      }
      if (!match(TokenType::COMMA))
        break;
    }
    expect(TokenType::RPAREN, "Expected ')' after arguments");
    return std::make_unique<Expr>(NewExpr{className, std::move(args), std::move(namedArgs), line});
  }

  // NOTE: `delete` is handled in parsePostfix(), not here, so that its
  // operand can carry index/member/call suffixes (`delete L[0]`).

  // List literal [a, b, c]
  if (check(TokenType::LBRACKET)) {
    advance();
    std::vector<ExprPtr> elems;
    while (!check(TokenType::RBRACKET) && !isAtEnd()) {
      elems.push_back(parseExpr());
      if (!match(TokenType::COMMA))
        break;
    }
    expect(TokenType::RBRACKET, "Expected ']'");
    return std::make_unique<Expr>(ListLitExpr{std::move(elems), line});
  }

  // Dict literal {key: val, ...}
  if (check(TokenType::LBRACE)) {
    advance();
    std::vector<std::pair<ExprPtr, ExprPtr>> pairs;
    while (!check(TokenType::RBRACE) && !isAtEnd()) {
      auto key = parseExpr();
      expect(TokenType::COLON, "Expected ':' in dict literal");
      auto val = parseExpr();
      pairs.push_back({std::move(key), std::move(val)});
      if (!match(TokenType::COMMA))
        break;
    }
    expect(TokenType::RBRACE, "Expected '}'");
    return std::make_unique<Expr>(DictLitExpr{std::move(pairs), line});
  }

  // Grouped expression
  if (check(TokenType::LPAREN)) {
    advance();
    auto expr = parseExpr();
    expect(TokenType::RPAREN, "Expected ')'");
    return expr;
  }

  // Identifier
  if (check(TokenType::IDENT) || check(TokenType::THIS_KW)) {
    auto name = advance().value;
    return std::make_unique<Expr>(IdentExpr{name, line});
  }

  throw ParseError("Unexpected token '" + peek().value + "'", peek().line);
}

// --- parsePSString
// ------------------------------------------------------------

ExprPtr Parser::parsePSString(const std::string &raw, int line) {
  // Parse ps"..." raw content into segments
  // Segments: plain text or {expression with optional :format}
  std::vector<PSSegment> segments;
  size_t i = 0;
  std::string text;

  auto flush = [&]() {
    if (!text.empty()) {
      segments.push_back(PSSegment{false, text, nullptr, ""});
      text.clear();
    }
  };

  while (i < raw.size()) {
    if (raw[i] == '{') {
      flush();
      i++; // skip {
      // Read until matching }
      int depth = 1;
      std::string inner;
      while (i < raw.size() && depth > 0) {
        if (raw[i] == '{')
          depth++;
        if (raw[i] == '}') {
          depth--;
          if (depth == 0) {
            i++;
            break;
          }
        }
        inner += raw[i++];
      }
      // Check for format spec: ":join(', ')" etc.
      std::string fmtSpec;
      size_t colonPos = inner.rfind(':');
      if (colonPos != std::string::npos) {
        // Heuristic: if after colon there's a known format keyword
        std::string potFmt = inner.substr(colonPos + 1);
        if (potFmt.find("join") != std::string::npos ||
            potFmt.find("repeat") != std::string::npos ||
            potFmt.find("pad") != std::string::npos ||
            potFmt.find("upper") != std::string::npos ||
            potFmt.find("lower") != std::string::npos) {
          fmtSpec = potFmt;
          inner = inner.substr(0, colonPos);
        }
      }
      // Parse inner as expression
      try {
        Lexer subLex(inner);
        auto subToks = subLex.tokenize();
        Parser subPar(std::move(subToks));
        auto expr = subPar.parseExpr();
        segments.push_back(PSSegment{true, "", std::move(expr), fmtSpec});
      } catch (...) {
        // Fallback: treat as literal
        segments.push_back(PSSegment{false, "{" + inner + "}", nullptr, ""});
      }
    } else if (raw[i] == '\\') {
      i++;
      if (i < raw.size()) {
        switch (raw[i]) {
        case 'n':
          text += '\n';
          break;
        case 't':
          text += '\t';
          break;
        default:
          text += raw[i];
        }
        i++;
      }
    } else {
      text += raw[i++];
    }
  }
  flush();
  return std::make_unique<Expr>(PSStringExpr{std::move(segments), line});
}

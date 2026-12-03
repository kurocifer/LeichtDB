#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "sql/ast.h"
#include "sql/lexer.h"

namespace leichtdb {

class Parser {
 public:
  explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

  auto ParseStatement() -> Statement {
    Statement result;
    if (AcceptKeyword("CREATE")) {
      result = ParseCreate();
    } else if (AcceptKeyword("INSERT")) {
      result = ParseInsert();
    } else if (AcceptKeyword("SELECT")) {
      result = ParseSelect();
    } else if (AcceptKeyword("DELETE")) {
      result = ParseDelete();
    } else {
      Fail("expected CREATE, INSERT, SELECT or DELETE");
    }

    AcceptSymbol(";");
    if (Peek().type != TokenType::END) {
      Fail("unexpected '" + Peek().text + "' after end of statement");
    }
    return result;
  }

 private:
  /* ---------- statements ---------- */

  auto ParseCreate() -> CreateStmt {
    CreateStmt s;
    ExpectKeyword("TABLE");
    s.table = ExpectIdent("table name");
    ExpectSymbol("(");
    do {
      ColumnDef col;
      col.name = ExpectIdent("column name");
      col.type = ParseType();
      s.columns.push_back(col);
    } while (AcceptSymbol(","));
    ExpectSymbol(")");
    return s;
  }

  auto ParseType() -> TypeId {
    std::string name = ToUpper(ExpectIdent("column type"));
    if (name == "INT" || name == "INTEGER") {
      return TypeId::INTEGER;
    }
    if (name == "BOOL" || name == "BOOLEAN") {
      return TypeId::BOOLEAN;
    }
    if (name == "VARCHAR" || name == "TEXT") {
      // allow and ignore a length: VARCHAR(20)
      if (AcceptSymbol("(")) {
        if (Peek().type != TokenType::NUMBER) {
          Fail("expected a number inside VARCHAR(...)");
        }
        Advance();
        ExpectSymbol(")");
      }
      return TypeId::VARCHAR;
    }
    Fail("unknown column type '" + name + "'");
  }

  auto ParseInsert() -> InsertStmt {
    InsertStmt s;
    ExpectKeyword("INTO");
    s.table = ExpectIdent("table name");
    ExpectKeyword("VALUES");
    do {
      ExpectSymbol("(");
      std::vector<Value> row;
      do {
        row.push_back(ParseLiteral());
      } while (AcceptSymbol(","));
      ExpectSymbol(")");
      s.rows.push_back(std::move(row));
    } while (AcceptSymbol(","));
    return s;
  }

  auto ParseSelect() -> SelectStmt {
    SelectStmt s;
    if (AcceptSymbol("*")) {
      s.star = true;
    } else {
      do {
        s.columns.push_back(ExpectIdent("column name"));
      } while (AcceptSymbol(","));
    }
    ExpectKeyword("FROM");
    s.table = ExpectIdent("table name");
    if (AcceptKeyword("WHERE")) {
      s.where = ParseOr();
    }
    return s;
  }

  auto ParseDelete() -> DeleteStmt {
    DeleteStmt s;
    ExpectKeyword("FROM");
    s.table = ExpectIdent("table name");
    if (AcceptKeyword("WHERE")) {
      s.where = ParseOr();
    }
    return s;
  }

  /* ---------- expressions ---------- */

  auto ParseOr() -> ParsedExprRef {
    auto left = ParseAnd();
    while (AcceptKeyword("OR")) {
      left = MakeLogic(LogicOp::OR, left, ParseAnd());
    }
    return left;
  }

  auto ParseAnd() -> ParsedExprRef {
    auto left = ParseComparison();
    while (AcceptKeyword("AND")) {
      left = MakeLogic(LogicOp::AND, left, ParseComparison());
    }
    return left;
  }

  auto ParseComparison() -> ParsedExprRef {
    auto left = ParsePrimary();
    auto op = TryCompareOp();
    if (!op.has_value()) {
      return left;
    }
    auto right = ParsePrimary();
    auto e = std::make_shared<ParsedExpr>();
    e->kind = ParsedExpr::Kind::COMPARE;
    e->cmp_op = *op;
    e->left = left;
    e->right = right;
    return e;
  }

  auto ParsePrimary() -> ParsedExprRef {
    // ( expression )
    if (AcceptSymbol("(")) {
      auto inner = ParseOr();
      ExpectSymbol(")");
      return inner;
    }

    auto e = std::make_shared<ParsedExpr>();
    const Token &t = Peek();

    if (t.type == TokenType::NUMBER || t.type == TokenType::STRING || IsKeyword("TRUE") || IsKeyword("FALSE")) {
      e->kind = ParsedExpr::Kind::LITERAL;
      e->literal = ParseLiteral();
      return e;
    }

    if (t.type == TokenType::IDENT) {
      e->kind = ParsedExpr::Kind::COLUMN;
      e->column = Advance().text;
      return e;
    }

    Fail("expected a value or column name but got '" + t.text + "'");
  }

  auto ParseLiteral() -> Value {
    Token t = Advance();
    if (t.type == TokenType::NUMBER) {
      try {
        return Value::Integer(std::stoi(t.text));
      } catch (const std::exception &) {
        Fail("integer out of range: " + t.text);
      }
    }
    if (t.type == TokenType::STRING) {
      return Value::Varchar(t.text);
    }
    if (t.type == TokenType::IDENT && ToUpper(t.text) == "TRUE") {
      return Value::Boolean(true);
    }
    if (t.type == TokenType::IDENT && ToUpper(t.text) == "FALSE") {
      return Value::Boolean(false);
    }
    Fail("expected a literal value but got '" + t.text + "'");
  }

  auto TryCompareOp() -> std::optional<CompareOp> {
    const Token &t = Peek();
    if (t.type != TokenType::SYMBOL) {
      return std::nullopt;
    }
    CompareOp op;
    if (t.text == "=") {
      op = CompareOp::EQ;
    } else if (t.text == "!=" || t.text == "<>") {
      op = CompareOp::NE;
    } else if (t.text == "<") {
      op = CompareOp::LT;
    } else if (t.text == "<=") {
      op = CompareOp::LE;
    } else if (t.text == ">") {
      op = CompareOp::GT;
    } else if (t.text == ">=") {
      op = CompareOp::GE;
    } else {
      return std::nullopt;
    }
    Advance();
    return op;
  }

  static auto MakeLogic(LogicOp op, ParsedExprRef left, ParsedExprRef right) -> ParsedExprRef {
    auto e = std::make_shared<ParsedExpr>();
    e->kind = ParsedExpr::Kind::LOGIC;
    e->logic_op = op;
    e->left = std::move(left);
    e->right = std::move(right);
    return e;
  }

  /* ---------- token helpers ---------- */

  auto Peek() const -> const Token & { return tokens_[pos_]; }

  auto Advance() -> Token {
    Token t = tokens_[pos_];
    if (pos_ + 1 < tokens_.size()) {
      pos_++;  // never move past the END token
    }
    return t;
  }

  auto IsKeyword(const std::string &kw) const -> bool {
    return Peek().type == TokenType::IDENT && ToUpper(Peek().text) == kw;
  }

  auto AcceptKeyword(const std::string &kw) -> bool {
    if (IsKeyword(kw)) {
      Advance();
      return true;
    }
    return false;
  }

  void ExpectKeyword(const std::string &kw) {
    if (!AcceptKeyword(kw)) {
      Fail("expected " + kw + " but got '" + Peek().text + "'");
    }
  }

  auto AcceptSymbol(const std::string &sym) -> bool {
    if (Peek().type == TokenType::SYMBOL && Peek().text == sym) {
      Advance();
      return true;
    }
    return false;
  }

  void ExpectSymbol(const std::string &sym) {
    if (!AcceptSymbol(sym)) {
      Fail("expected '" + sym + "' but got '" + Peek().text + "'");
    }
  }

  auto ExpectIdent(const std::string &what) -> std::string {
    if (Peek().type != TokenType::IDENT) {
      Fail("expected " + what + " but got '" + Peek().text + "'");
    }
    return Advance().text;
  }

  [[noreturn]] void Fail(const std::string &msg) const { throw std::runtime_error("syntax error: " + msg); }

  std::vector<Token> tokens_;
  size_t pos_{0};
};

}  // namespace leichtdb
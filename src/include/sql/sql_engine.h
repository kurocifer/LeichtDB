#pragma once

#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "catalog/catalog.h"
#include "execution/execution.h"
#include "sql/ast.h"
#include "sql/parser.h"

namespace leichtdb {

class SqlEngine {
 public:
  explicit SqlEngine(Catalog *catalog) : catalog_(catalog) {}

  /** Parses and runs one statement, writing the result to `out`. Throws std::runtime_error on any error. */
  void Execute(const std::string &sql, std::ostream &out) {
    Parser parser(Tokenize(sql));
    Statement stmt = parser.ParseStatement();

    if (auto *s = std::get_if<CreateStmt>(&stmt)) {
      ExecCreate(*s, out);
    } else if (auto *s = std::get_if<InsertStmt>(&stmt)) {
      ExecInsert(*s, out);
    } else if (auto *s = std::get_if<SelectStmt>(&stmt)) {
      std::cout << "Executing select" << std::endl;

      std::cout << s->table << " " << s->columns.size() << std::endl;

      ExecSelect(*s, out);
    } else if (auto *s = std::get_if<DeleteStmt>(&stmt)) {
      ExecDelete(*s, out);
    }
  }

 private:
  /* ---------- statements ---------- */

  void ExecCreate(const CreateStmt &s, std::ostream &out) {
    std::vector<Column> columns;
    for (const auto &def : s.columns) {
      for (const auto &existing : columns) {
        if (existing.GetName() == def.name) {
          throw std::runtime_error("duplicate column name '" + def.name + "'");
        }
      }
      columns.emplace_back(def.name, def.type);
    }

    if (catalog_->CreateTable(s.table, Schema(columns)) == nullptr) {
      throw std::runtime_error("table '" + s.table + "' already exists");
    }
    out << "table '" << s.table << "' created\n";
  }

  void ExecInsert(const InsertStmt &s, std::ostream &out) {
    TableInfo *table = GetTable(s.table);
    const Schema &schema = table->schema_;

    // check every row before inserting anything
    for (const auto &row : s.rows) {
      if (row.size() != schema.GetColumnCount()) {
        throw std::runtime_error("table '" + s.table + "' has " + std::to_string(schema.GetColumnCount()) +
                                 " columns but " + std::to_string(row.size()) + " values were given");
      }
      for (size_t i = 0; i < row.size(); i++) {
        if (row[i].GetType() != schema.GetColumn(i).GetType()) {
          throw std::runtime_error("type mismatch for column '" + schema.GetColumn(i).GetName() + "'");
        }
      }
    }

    InsertExecutor exec(table, s.rows);
    Print(exec, out);
  }

  void ExecSelect(const SelectStmt &s, std::ostream &out) {
    TableInfo *table = GetTable(s.table);
    std::unique_ptr<Executor> root = BuildScan(table, s.where);

    if (!s.star) {
      std::vector<ExprRef> exprs;
      std::vector<Column> out_columns;
      for (const auto &name : s.columns) {
        std::cout << "is it here I am stucked ???" << std::endl;
        auto idx = table->schema_.GetColumnIdx(name);
        if (!idx.has_value()) {
          throw std::runtime_error("no such column '" + name + "' in table '" + s.table + "'");
        }
        exprs.push_back(std::make_shared<ColumnExpr>(*idx));
        out_columns.emplace_back(name, table->schema_.GetColumn(*idx).GetType());
      }
      root = std::make_unique<ProjectionExecutor>(std::move(root), std::move(exprs), Schema(out_columns));
    }

    Print(*root, out);
  }

  void ExecDelete(const DeleteStmt &s, std::ostream &out) {
    TableInfo *table = GetTable(s.table);
    DeleteExecutor exec(table, BuildScan(table, s.where));
    Print(exec, out);
  }

  /* ---------- planning ---------- */

  /** SeqScan, wrapped in a Filter if there is a WHERE clause. */
  auto BuildScan(TableInfo *table, const ParsedExprRef &where) -> std::unique_ptr<Executor> {
    std::unique_ptr<Executor> plan = std::make_unique<SeqScanExecutor>(table);
    if (where != nullptr) {
      Bound pred = Bind(*where, table->schema_);
      if (pred.type != TypeId::BOOLEAN) {
        throw std::runtime_error("WHERE condition must be true/false");
      }
      plan = std::make_unique<FilterExecutor>(std::move(plan), pred.expr);
    }
    return plan;
  }

  /* ---------- binding ---------- */

  struct Bound {
    ExprRef expr;
    TypeId type;
  };

  /** Turns a parsed expression (names) into a real expression (positions), checking types on the way. */
  auto Bind(const ParsedExpr &p, const Schema &schema) -> Bound {
    switch (p.kind) {
      case ParsedExpr::Kind::COLUMN: {
        auto idx = schema.GetColumnIdx(p.column);
        if (!idx.has_value()) {
          throw std::runtime_error("no such column '" + p.column + "'");
        }
        return {std::make_shared<ColumnExpr>(*idx), schema.GetColumn(*idx).GetType()};
      }
      case ParsedExpr::Kind::LITERAL:
        return {std::make_shared<ConstantExpr>(*p.literal), p.literal->GetType()};
      case ParsedExpr::Kind::COMPARE: {
        Bound l = Bind(*p.left, schema);
        Bound r = Bind(*p.right, schema);
        if (l.type != r.type) {
          throw std::runtime_error("cannot compare values of different types");
        }
        return {std::make_shared<ComparisonExpr>(p.cmp_op, l.expr, r.expr), TypeId::BOOLEAN};
      }
      case ParsedExpr::Kind::LOGIC: {
        Bound l = Bind(*p.left, schema);
        Bound r = Bind(*p.right, schema);
        if (l.type != TypeId::BOOLEAN || r.type != TypeId::BOOLEAN) {
          throw std::runtime_error("AND / OR need true/false conditions on both sides");
        }
        return {std::make_shared<LogicExpr>(p.logic_op, l.expr, r.expr), TypeId::BOOLEAN};
      }
    }
    throw std::runtime_error("internal error: unknown expression kind");
  }

  /* ---------- helpers ---------- */

  auto GetTable(const std::string &name) -> TableInfo * {
    TableInfo *table = catalog_->GetTable(name);
    if (table == nullptr) {
      throw std::runtime_error("no such table '" + name + "'");
    }
    return table;
  }

  /** Runs a plan to completion and prints it as a small table. */
  void Print(Executor &root, std::ostream &out) {
    root.Init();
    const Schema &schema = root.OutputSchema();

    for (size_t i = 0; i < schema.GetColumnCount(); i++) {
      out << (i == 0 ? "" : " | ") << schema.GetColumn(i).GetName();
    }
    out << "\n------\n";

    size_t rows = 0;
    Tuple t;
    while (root.Next(&t)) {
      for (size_t i = 0; i < schema.GetColumnCount(); i++) {
        out << (i == 0 ? "" : " | ") << schema.GetValue(t, i).ToString();
      }
      out << "\n";
      rows++;
    }
    out << "(" << rows << (rows == 1 ? " row)\n" : " rows)\n");
  }

  Catalog *catalog_;
};

}  // namespace leichtdb
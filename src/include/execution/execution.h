#pragma once

#include <iostream>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "catalog/catalog.h"
#include "catalog/schema.h"
#include "execution/expressions.h"
#include "storage/table/table_iterator.h"
#include "storage/table/tuple.h"
#include "type/value.h"

namespace leichtdb {

class Executor {
 public:
  virtual ~Executor() = default;
  virtual void Init() = 0;
  virtual auto Next(Tuple *out) -> bool = 0;
  virtual auto OutputSchema() const -> const Schema & = 0;
};

/** Reads every live row of a table. */
class SeqScanExecutor : public Executor {
 public:
  explicit SeqScanExecutor(TableInfo *table) : table_(table) {}

  void Init() override { iter_.emplace(table_->heap_.get()); }

  auto Next(Tuple *out) -> bool override {
    if (iter_->IsEnd()) {
      return false;
    }
    *out = iter_->GetTuple();
    iter_->Next();
    return true;
  }

  auto OutputSchema() const -> const Schema & override { return table_->schema_; }

 private:
  TableInfo *table_;
  std::optional<TableIterator> iter_;
};

/** Passes through only the rows for which the predicate is true. */
class FilterExecutor : public Executor {
 public:
  FilterExecutor(std::unique_ptr<Executor> child, ExprRef predicate)
      : child_(std::move(child)), predicate_(std::move(predicate)) {}

  void Init() override { child_->Init(); }

  auto Next(Tuple *out) -> bool override {
    while (child_->Next(out)) {
      if (predicate_->Evaluate(*out, child_->OutputSchema()).GetAsBool()) {
        return true;
      }
    }
    return false;
  }

  auto OutputSchema() const -> const Schema & override { return child_->OutputSchema(); }

 private:
  std::unique_ptr<Executor> child_;
  ExprRef predicate_;
};

/** Builds new rows by evaluating a list of expressions on each input row. */
class ProjectionExecutor : public Executor {
 public:
  ProjectionExecutor(std::unique_ptr<Executor> child, std::vector<ExprRef> exprs, Schema output_schema)
      : child_(std::move(child)), exprs_(std::move(exprs)), schema_(std::move(output_schema)) {}

  void Init() override { child_->Init(); }

  auto Next(Tuple *out) -> bool override {
    Tuple in;
    if (!child_->Next(&in)) {
      return false;
    }
    std::vector<Value> values;
    for (const auto &e : exprs_) {
      values.push_back(e->Evaluate(in, child_->OutputSchema()));
    }
    *out = schema_.MakeTuple(values);
    return true;
  }

  auto OutputSchema() const -> const Schema & override { return schema_; }

 private:
  std::unique_ptr<Executor> child_;
  std::vector<ExprRef> exprs_;
  Schema schema_;
};

/** Inserts the given rows. Produces one output row: how many were inserted. */
class InsertExecutor : public Executor {
 public:
  InsertExecutor(TableInfo *table, std::vector<std::vector<Value>> rows)
      : table_(table), rows_(std::move(rows)), schema_({Column("inserted", TypeId::INTEGER)}) {}

  void Init() override { done_ = false; }

  auto Next(Tuple *out) -> bool override {
    if (done_) {
      return false;
    }
    done_ = true;

    int32_t count = 0;
    for (const auto &row : rows_) {
      if (table_->heap_->InsertTuple(table_->schema_.MakeTuple(row)).has_value()) {
        count++;
      }
    }
    *out = schema_.MakeTuple({Value::Integer(count)});
    return true;
  }

  auto OutputSchema() const -> const Schema & override { return schema_; }

 private:
  TableInfo *table_;
  std::vector<std::vector<Value>> rows_;
  Schema schema_;
  bool done_{false};
};

/** Marks every row produced by the child as deleted. Produces one row: the count. */
class DeleteExecutor : public Executor {
 public:
  DeleteExecutor(TableInfo *table, std::unique_ptr<Executor> child)
      : table_(table), child_(std::move(child)), schema_({Column("deleted", TypeId::INTEGER)}) {}

  void Init() override {
    child_->Init();
    done_ = false;
  }

  auto Next(Tuple *out) -> bool override {
    if (done_) {
      return false;
    }
    done_ = true;

    int32_t count = 0;
    Tuple t;
    while (child_->Next(&t)) {
      table_->heap_->UpdateTupleMeta(TupleMeta{true}, t.GetRid());
      count++;
    }
    *out = schema_.MakeTuple({Value::Integer(count)});
    return true;
  }

  auto OutputSchema() const -> const Schema & override { return schema_; }

 private:
  TableInfo *table_;
  std::unique_ptr<Executor> child_;
  Schema schema_;
  bool done_{false};
};

/** Runs a plan to completion and prints every output row. */
inline void RunAndPrint(Executor &root) {
  root.Init();
  const Schema &schema = root.OutputSchema();
  Tuple t;
  while (root.Next(&t)) {
    for (size_t i = 0; i < schema.GetColumnCount(); i++) {
      std::cout << schema.GetValue(t, i).ToString() << " | ";
    }
    std::cout << "\n";
  }
}

}  // namespace leichtdb
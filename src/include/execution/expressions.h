#pragma once

#include <memory>
#include <utility>

#include "catalog/schema.h"
#include "storage/table/tuple.h"
#include "type/value.h"

namespace leichtdb {

class Expression {
 public:
  virtual ~Expression() = default;
  virtual auto Evaluate(const Tuple &tuple, const Schema &schema) const -> Value = 0;
};

using ExprRef = std::shared_ptr<const Expression>;

class ColumnExpr : public Expression {
 public:
  explicit ColumnExpr(size_t col_idx) : col_idx_(col_idx) {}

  auto Evaluate(const Tuple &tuple, const Schema &schema) const -> Value override {
    return schema.GetValue(tuple, col_idx_);
  }

 private:
  size_t col_idx_;
};

class ConstantExpr : public Expression {
 public:
  explicit ConstantExpr(Value value) : value_(std::move(value)) {}

  auto Evaluate(const Tuple &, const Schema &) const -> Value override { return value_; }

 private:
  Value value_;
};

enum class CompareOp { EQ, NE, LT, LE, GT, GE };

class ComparisonExpr : public Expression {
 public:
  ComparisonExpr(CompareOp op, ExprRef left, ExprRef right)
      : op_(op), left_(std::move(left)), right_(std::move(right)) {}

  auto Evaluate(const Tuple &tuple, const Schema &schema) const -> Value override {
    int c = left_->Evaluate(tuple, schema).Compare(right_->Evaluate(tuple, schema));
    switch (op_) {
      case CompareOp::EQ:
        return Value::Boolean(c == 0);
      case CompareOp::NE:
        return Value::Boolean(c != 0);
      case CompareOp::LT:
        return Value::Boolean(c < 0);
      case CompareOp::LE:
        return Value::Boolean(c <= 0);
      case CompareOp::GT:
        return Value::Boolean(c > 0);
      case CompareOp::GE:
        return Value::Boolean(c >= 0);
    }
    return Value::Boolean(false);
  }

 private:
  CompareOp op_;
  ExprRef left_;
  ExprRef right_;
};

enum class LogicOp { AND, OR };

class LogicExpr : public Expression {
 public:
  LogicExpr(LogicOp op, ExprRef left, ExprRef right)
      : op_(op), left_(std::move(left)), right_(std::move(right)) {}

  auto Evaluate(const Tuple &tuple, const Schema &schema) const -> Value override {
    bool l = left_->Evaluate(tuple, schema).GetAsBool();
    bool r = right_->Evaluate(tuple, schema).GetAsBool();
    return Value::Boolean(op_ == LogicOp::AND ? (l && r) : (l || r));
  }

 private:
  LogicOp op_;
  ExprRef left_;
  ExprRef right_;
};

}  // namespace leichtdb
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "storage/table/tuple.h"
#include "type/value.h"

namespace leichtdb {

class Column {
 public:
  Column(std::string name, TypeId type) : name_(std::move(name)), type_(type) {}

  auto GetName() const -> const std::string & { return name_; }
  auto GetType() const -> TypeId { return type_; }

 private:
  std::string name_;
  TypeId type_;
};

class Schema {
 public:
  explicit Schema(std::vector<Column> columns) : columns_(std::move(columns)) {}

  auto GetColumnCount() const -> size_t { return columns_.size(); }
  auto GetColumn(size_t idx) const -> const Column & { return columns_[idx]; }

  auto GetColumnIdx(const std::string &name) const -> std::optional<size_t> {
    for (size_t i = 0; i < columns_.size(); i++) {
      if (columns_[i].GetName() == name) {
        return i;
      }
    }
    return std::nullopt;
  }

  // pack values into bytes
  auto MakeTuple(const std::vector<Value> &values) const -> Tuple {
    if (values.size() != columns_.size()) {
      std::cerr << "Schema::MakeTuple: wrong number of values" << std::endl;
      std::abort();
    }

    std::vector<char> buf;
    auto append = [&buf](const void *src, size_t n) {
      const char *c = static_cast<const char *>(src);
      buf.insert(buf.end(), c, c + n);
    };

    for (size_t i = 0; i < columns_.size(); i++) {
      const Value &v = values[i];
      if (v.GetType() != columns_[i].GetType()) {
        std::cerr << "Schema::MakeTuple: type mismatch in column " << i << std::endl;
        std::abort();
      }
      switch (v.GetType()) {
        case TypeId::INTEGER: {
          int32_t x = v.GetAsInt();
          append(&x, sizeof(x));
          break;
        }
        case TypeId::BOOLEAN: {
          char b = v.GetAsBool() ? 1 : 0;
          append(&b, 1);
          break;
        }
        case TypeId::VARCHAR: {
          const std::string &s = v.GetAsString();
          uint32_t len = static_cast<uint32_t>(s.size());
          append(&len, sizeof(len));
          append(s.data(), s.size());
          break;
        }
      }
    }
    return Tuple(std::move(buf));
  }

  // unpack column `idx` out of the bytes
  auto GetValue(const Tuple &tuple, size_t idx) const -> Value {
    const char *p = tuple.GetData();
    size_t off = 0;

    for (size_t i = 0; i <= idx; i++) {
      switch (columns_[i].GetType()) {
        case TypeId::INTEGER: {
          if (i == idx) {
            int32_t x;
            std::memcpy(&x, p + off, sizeof(x));
            return Value::Integer(x);
          }
          off += sizeof(int32_t);
          break;
        }
        case TypeId::BOOLEAN: {
          if (i == idx) {
            return Value::Boolean(p[off] != 0);
          }
          off += 1;
          break;
        }
        case TypeId::VARCHAR: {
          uint32_t len;
          std::memcpy(&len, p + off, sizeof(len));
          if (i == idx) {
            return Value::Varchar(std::string(p + off + sizeof(len), len));
          }
          off += sizeof(len) + len;
          break;
        }
      }
    }
    std::abort();  // unreachable: idx was out of range
  }

 private:
  std::vector<Column> columns_;
};

}  // namespace leichtdb
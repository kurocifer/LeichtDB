#pragma once
#include <cstdint>
#include <string>

namespace leichtdb {
    enum TypeId {BOOLEAN, INTEGER, VARCHAR};

    class Value {
    public:
        static auto Boolean(bool v) -> Value {
            Value r(TypeId::BOOLEAN);
            r.int_ = v ? 1 : 0;
            return r;
        }

        static auto Integer(int32_t v) -> Value {
            Value r(TypeId::INTEGER);
            r.int_ = v;
            return r;
        }

        static auto Varchar(std::string v) -> Value {
            Value r(TypeId::VARCHAR);
            r.str_ = std::move(v);
            return r;
        }

        auto GetType() const -> TypeId {return type_;}
        auto GetAsBool() const -> bool {return int_ != 0;}
        auto GetAsInt() const -> int32_t {return int_;}
        auto GetAsString() const -> const std::string & {return str_;}

        // returns negative if this < other, 0 if equal, positive if this > other
        auto Compare(const Value &other) const -> int {
            if (type_ == TypeId::VARCHAR) {
                int c = str_.compare(other.str_);
                return (c > 0) - (c < 0);
            }
            return (int_ > other.int_) - (int_ < other.int_);
        }

        auto ToString() const -> std::string {
            switch (type_) {
                case TypeId::BOOLEAN:
                    return int_ != 0 ? "true" : "false";
                case TypeId::INTEGER:
                    return std::to_string(int_);
                case TypeId::VARCHAR:
                    return str_;
            }
            return "";
        }

    private:
        explicit Value(TypeId type) : type_(type) {}

        TypeId type_;
        int32_t int_{0}; // used both for int and boolean
        std::string str_;
    };
}

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "execution/expressions.h"
#include "type/value.h"

namespace leichtdb {

    /** A WHERE expression as written in the SQL text: names are still just strings. */
    struct ParsedExpr {
        enum class Kind { COLUMN, LITERAL, COMPARE, LOGIC };

        Kind kind{Kind::COLUMN};
        std::string column;            // for COLUMN
        std::optional<Value> literal;  // for LITERAL
        CompareOp cmp_op{CompareOp::EQ};
        LogicOp logic_op{LogicOp::AND};
        std::shared_ptr<ParsedExpr> left;   // for COMPARE and LOGIC
        std::shared_ptr<ParsedExpr> right;
    };
    using ParsedExprRef = std::shared_ptr<ParsedExpr>;

    struct ColumnDef {
        std::string name;
        TypeId type{TypeId::INTEGER};
    };

    struct CreateStmt {
        std::string table;
        std::vector<ColumnDef> columns;
    };

    struct InsertStmt {
        std::string table;
        std::vector<std::vector<Value>> rows;
    };

    struct SelectStmt {
        std::string table;
        bool star{false};
        std::vector<std::string> columns;
        ParsedExprRef where;  // nullptr if there is no WHERE
    };

    struct DeleteStmt {
        std::string table;
        ParsedExprRef where;  // nullptr if there is no WHERE
    };

    using Statement = std::variant<CreateStmt, InsertStmt, SelectStmt, DeleteStmt>;

}  // namespace leichtdb
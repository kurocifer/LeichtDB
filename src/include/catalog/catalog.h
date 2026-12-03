#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "buffer/buffer_pool_manager.h"
#include "catalog/schema.h"
#include "storage/table/table_heap.h"

namespace leichtdb {

    // Schema holds a vector for the tables columns. Holds their name and type
    // grants access to table tuples (Rows)
    struct TableInfo {
        TableInfo(std::string name, Schema schema, std::unique_ptr<TableHeap> heap)
            : name_(std::move(name)), schema_(std::move(schema)), heap_(std::move(heap)) {}

        std::string name_;
        Schema schema_;
        std::unique_ptr<TableHeap> heap_;
    };

    class Catalog {
    public:
        explicit Catalog(BufferPoolManager *bpm) : bpm_(bpm) {}

        // returns nullptr if a table with that name already exists
        auto CreateTable(const std::string &name, const Schema &schema) -> TableInfo * {
            if (tables_.count(name) > 0) {
                return nullptr;
            }
            auto info = std::make_unique<TableInfo>(name, schema, std::make_unique<TableHeap>(bpm_));
            TableInfo *raw = info.get();
            tables_[name] = std::move(info);
            return raw;
        }

        // returns nullptr if there is no such table
        auto GetTable(const std::string &name) -> TableInfo * {
            auto it = tables_.find(name);
            return it == tables_.end() ? nullptr : it->second.get();
        }

    private:
        BufferPoolManager *bpm_;
        std::unordered_map<std::string, std::unique_ptr<TableInfo>> tables_;
    };

}  // namespace leichtdb
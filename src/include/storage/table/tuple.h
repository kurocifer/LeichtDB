#pragma once
#include <cstdint>
#include <vector>

#include "rid.h"

namespace leichtdb {

    struct TupleMeta {
        bool is_deleted_{false};
    };

    class Tuple {
    public:
        Tuple() = default;

        Tuple(const char *data, uint32_t size) : data_(data, data + size) {}

        explicit Tuple(std::vector<char> data) : data_(std::move(data)) {}

        auto GetData() const -> const char * { return data_.data(); }

        auto GetLength() const -> uint32_t { return static_cast<uint32_t>(data_.size()); }

        auto GetRid() const -> RID { return rid_; }

        void SetRid(RID rid) { rid_ = rid; }

    private:
        RID rid_{};
        std::vector<char> data_;
    };
}

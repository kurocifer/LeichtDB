#pragma once

#include <mutex>
#include <optional>
#include <utility>

#include "buffer/buffer_pool_manager.h"
#include "common/config.h"
#include "storage/table/rid.h"
#include "storage/table/tuple.h"

namespace leichtdb {

    class TableHeap {
    public:
        explicit TableHeap(BufferPoolManager *bpm);

        auto InsertTuple(const Tuple &tuple) -> std::optional<RID>;
        auto GetTuple(RID rid) const -> std::pair<TupleMeta, Tuple>;
        auto GetTupleMeta(RID rid) const -> TupleMeta;
        void UpdateTupleMeta(const TupleMeta &meta, RID rid);

        auto GetFirstPageId() const -> page_id_t { return first_page_id_; }

        auto FindFrom(RID start) -> std::optional<RID>;

    private:
        BufferPoolManager *bpm_;
        page_id_t first_page_id_;
        page_id_t last_page_id_;
        std::mutex latch_;
    };

}
#pragma once

#include <optional>

#include "storage/table/table_heap.h"

namespace leichtdb {

    class TableIterator {
    public:
        explicit TableIterator(TableHeap *heap)
            : heap_(heap), rid_(heap->FindFrom(RID(heap->GetFirstPageId(), 0))) {}

        auto IsEnd() const -> bool { return !rid_.has_value(); }

        auto GetRID() const -> RID { return *rid_; }

        auto GetTuple() const -> Tuple { return heap_->GetTuple(*rid_).second; }

        void Next() { rid_ = heap_->FindFrom(RID(rid_->GetPageId(), rid_->GetSlotNum() + 1)); }

    private:
        TableHeap *heap_;
        std::optional<RID> rid_;
    };

}  // namespace leichtdb
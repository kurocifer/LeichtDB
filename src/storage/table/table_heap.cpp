#include "storage/table/table_heap.h"

#include "storage/page/page_guard.h"
#include "storage/table/table_page.h"

namespace leichtdb {

    TableHeap::TableHeap(BufferPoolManager *bpm) : bpm_(bpm) {
        first_page_id_ = bpm_->NewPage();
        last_page_id_ = first_page_id_;

        auto guard = bpm_->WritePage(first_page_id_);
        guard.AsMut<TablePage>()->Init();
    }

    auto TableHeap::InsertTuple(const Tuple &tuple) -> std::optional<RID> {
        if (tuple.GetLength() > TablePage::MaxTupleSize()) {
            return std::nullopt;
        }

        std::scoped_lock lock(latch_);

        auto last_guard = bpm_->WritePage(last_page_id_);
        auto *last_page = last_guard.AsMut<TablePage>();

        auto slot = last_page->InsertTuple(tuple);
        if (slot.has_value()) {
            return RID(last_page_id_, *slot);
        }

        // last page is full: make a new page and chain it on
        page_id_t new_page_id = bpm_->NewPage();
        auto new_guard = bpm_->WritePage(new_page_id);
        auto *new_page = new_guard.AsMut<TablePage>();
        new_page->Init();

        last_page->SetNextPageId(new_page_id);
        last_page_id_ = new_page_id;

        slot = new_page->InsertTuple(tuple);
        return RID(new_page_id, slot.value());
    }

    auto TableHeap::GetTuple(RID rid) const -> std::pair<TupleMeta, Tuple> {
        auto guard = bpm_->ReadPage(rid.GetPageId());
        auto [meta, tuple] = guard.As<TablePage>()->GetTuple(rid.GetSlotNum());
        tuple.SetRid(rid);
        return {meta, std::move(tuple)};
    }

    auto TableHeap::GetTupleMeta(RID rid) const -> TupleMeta {
        auto guard = bpm_->ReadPage(rid.GetPageId());
        return guard.As<TablePage>()->GetTupleMeta(rid.GetSlotNum());
    }

    void TableHeap::UpdateTupleMeta(const TupleMeta &meta, RID rid) {
        auto guard = bpm_->WritePage(rid.GetPageId());
        guard.AsMut<TablePage>()->UpdateTupleMeta(meta, rid.GetSlotNum());
    }

    auto TableHeap::FindFrom(RID start) -> std::optional<RID> {
        page_id_t page_id = start.GetPageId();
        uint32_t slot = start.GetSlotNum();

        while (page_id != INVALID_PAGE_ID) {
            auto guard = bpm_->ReadPage(page_id);
            auto *page = guard.As<TablePage>();

            for (; slot < page->GetNumTuples(); slot++) {
                if (!page->GetTupleMeta(slot).is_deleted_) {
                    return RID(page_id, slot);
                }
            }

            page_id = page->GetNextPageId();
            slot = 0;
        }
        return std::nullopt;
    }

}
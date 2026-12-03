#include "storage/table/table_page.h"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace leichtdb {

    static_assert(sizeof(TablePage) < LEICHT_DB_PAGE_SIZE, "header must fit in a page");

    void TablePage::Init() {
        next_page_id_ = INVALID_PAGE_ID;
        num_tuples_ = 0;
        tuple_area_start_ = LEICHT_DB_PAGE_SIZE;
    }

    auto TablePage::GetNextPageId() const -> page_id_t { return next_page_id_; }

    void TablePage::SetNextPageId(page_id_t next_page_id) { next_page_id_ = next_page_id; }

    auto TablePage::GetNumTuples() const -> uint32_t { return num_tuples_; }

    void TablePage::CheckSlot(uint32_t slot_num) const {
        if (slot_num >= num_tuples_) {
            std::cerr << "TablePage: invalid slot number " << slot_num << std::endl;
            std::abort();
        }
    }

    auto TablePage::InsertTuple(const Tuple &tuple) -> std::optional<uint32_t> {
        uint32_t slot_array_end = sizeof(TablePage) + num_tuples_ * sizeof(Slot);
        uint32_t free_space = tuple_area_start_ - slot_array_end;
        uint32_t needed = tuple.GetLength() + sizeof(Slot);

        if (needed > free_space) {
            return std::nullopt;
        }

        uint32_t new_offset = tuple_area_start_ - tuple.GetLength();
        std::memcpy(Base() + new_offset, tuple.GetData(), tuple.GetLength());

        uint32_t slot_num = num_tuples_;
        Slot *slot = SlotAt(slot_num);
        slot->offset_ = new_offset;
        slot->size_ = tuple.GetLength();
        slot->meta_ = TupleMeta{};

        tuple_area_start_ = new_offset;
        num_tuples_++;

        return slot_num;
    }

    auto TablePage::GetTuple(uint32_t slot_num) const -> std::pair<TupleMeta, Tuple> {
        CheckSlot(slot_num);
        const Slot *slot = SlotAt(slot_num);
        return {slot->meta_, Tuple(Base() + slot->offset_, slot->size_)};
    }

    auto TablePage::GetTupleMeta(uint32_t slot_num) const -> TupleMeta {
        CheckSlot(slot_num);
        return SlotAt(slot_num)->meta_;
    }

    void TablePage::UpdateTupleMeta(const TupleMeta &meta, uint32_t slot_num) {
        CheckSlot(slot_num);
        SlotAt(slot_num)->meta_ = meta;
    }

}  // namespace leichtdb
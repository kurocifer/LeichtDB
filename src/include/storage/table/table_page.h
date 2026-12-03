#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include "common/config.h"
#include "storage/table/rid.h"
#include "storage/table/tuple.h"

namespace leichtdb {

    class TablePage {
    public:
        TablePage() = delete;

        void Init();

        auto GetNextPageId() const -> page_id_t;
        void SetNextPageId(page_id_t next_page_id);
        auto GetNumTuples() const -> uint32_t;

        auto InsertTuple(const Tuple &tuple) -> std::optional<uint32_t>;
        auto GetTuple(uint32_t slot_num) const -> std::pair<TupleMeta, Tuple>;
        auto GetTupleMeta(uint32_t slot_num) const -> TupleMeta;
        void UpdateTupleMeta(const TupleMeta &meta, uint32_t slot_num);

        static auto MaxTupleSize() -> uint32_t {
            return static_cast<uint32_t>(LEICHT_DB_PAGE_SIZE - sizeof(TablePage) - sizeof(Slot));
        }

    private:
        struct Slot {
            uint32_t offset_;
            uint32_t size_;
            TupleMeta meta_;
        };

        auto Base() const -> const char * { return reinterpret_cast<const char *>(this); }
        auto Base() -> char * { return reinterpret_cast<char *>(this); }

        auto SlotAt(uint32_t slot_num) const -> const Slot * {
            return reinterpret_cast<const Slot *>(Base() + sizeof(TablePage)) + slot_num;
        }
        auto SlotAt(uint32_t slot_num) -> Slot * {
            return reinterpret_cast<Slot *>(Base() + sizeof(TablePage)) + slot_num;
        }

        void CheckSlot(uint32_t slot_num) const;

        page_id_t next_page_id_;
        uint32_t num_tuples_;
        uint32_t tuple_area_start_;
    };

}  // namespace leichtdb
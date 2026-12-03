#pragma once
#include <cstdint>
#include <string>

#include "common/config.h"

namespace leichtdb {

    class RID {

    public:
        RID() = default;

        RID(page_id_t pid, uint32_t slot_num) : pid_(pid), slot_num_(slot_num) {}

        auto GetPageId() const -> page_id_t {return pid_;}
        auto GetSlotNum() const -> uint32_t {return slot_num_;}

        void Set(page_id_t page_id, uint32_t slot_num) {
            pid_ = page_id;
            slot_num_ = slot_num;
        }

        auto operator==(const RID &other) const -> bool {
            return pid_ == other.pid_ && slot_num_ == other.slot_num_;
        }

        auto ToString() const -> std::string {
            return "(" + std::to_string(pid_) + ", " + std::to_string(slot_num_) + ")";
        }

    private:
        page_id_t pid_{INVALID_PAGE_ID};
        uint32_t slot_num_{0};
    };
}

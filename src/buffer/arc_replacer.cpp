#include "buffer/arc_replacer.h"
#include <cmath>
#include <optional>

namespace leichtdb {


ArcReplacer::ArcReplacer(size_t num_frames) : replacer_size_(num_frames) {}


auto ArcReplacer::Evict() -> std::optional<frame_id_t> {
  if (mru_.size() < mru_target_size_) {
    // evict from mfu
    auto frame_it = getEvictableFrame(mfu_);

    if (frame_it != mfu_.end()) {
      return ghostify(frame_it, mfu_, mfu_ghost_, ArcStatus::MFU_GHOST);
    } else {
      frame_it = getEvictableFrame(mru_);
      if (frame_it != mru_.end()) {
        return ghostify(frame_it, mru_, mru_ghost_, ArcStatus::MRU_GHOST);
      }
    }

  } else {
    // evict from mru
    auto frame_it = getEvictableFrame(mru_);

    if (frame_it != mru_.end()) {
      return ghostify(frame_it, mru_, mru_ghost_, ArcStatus::MRU_GHOST);
    } else {
      frame_it = getEvictableFrame(mfu_);
      if (frame_it != mfu_.end()) {
        return ghostify(frame_it, mfu_, mfu_ghost_, ArcStatus::MFU_GHOST);
      }
    }
  }

  return std::nullopt;
}

void ArcReplacer::RecordAccess(frame_id_t frame_id, page_id_t page_id, [[maybe_unused]] AccessType access_type) {
  // if the frame is in the alive map then move it to the top of the mfu list

  if (alive_map_.find(frame_id) != alive_map_.end()) {
    if (contains(mru_, frame_id)) {
      auto item = getItem(mru_, frame_id);
      mfu_.push_front(*item);
      mru_.erase(item);
    } else if (contains(mfu_, frame_id)) {
      auto item = getItem(mfu_, frame_id);
      mfu_.splice(mfu_.begin(), mfu_, item);
    }
  }

  // if it's a psudedo hit
  else if (ghost_map_.find(page_id) != ghost_map_.end()) {

    // if in the mru ghost list
    if (contains(mru_ghost_, page_id)) {
      auto mru_growth_size{0};

      if (mru_ghost_.size() >= mfu_ghost_.size()) {
        mru_growth_size = 1;
      } else {
        mru_growth_size = std::floor(mfu_ghost_.size() / mru_ghost_.size());
      }

      if ((mru_target_size_ + mru_growth_size) <= replacer_size_) {
        mru_target_size_ += mru_growth_size;
      }

      // move to the front of mfu_ list
      auto ghost_item = getItem(mru_ghost_, page_id);
      auto it = ghost_map_.find(page_id);

      auto &frameStatus = it->second;

      frameStatus->arc_status_ = ArcStatus::MFU;
      frameStatus->frame_id_ = frame_id;
      frameStatus->evictable_ = false;

      alive_map_[frame_id] = frameStatus;
      mfu_.push_front(frame_id);

      mru_ghost_.erase(ghost_item);
      ghost_map_.erase(it);

    } else if (contains(mfu_ghost_, page_id)) {
      auto mru_growth_size{0};

      // adjust target size
      if (mfu_ghost_.size() >= mru_ghost_.size()) {
        mru_growth_size = -1;
      } else {
        mru_growth_size = (std::floor(mru_ghost_.size() / mfu_ghost_.size())) * -1;
      }

      if ((mru_target_size_ + mru_growth_size) >= 0) {
        mru_target_size_ += mru_growth_size;
      }

      auto ghost_item = getItem(mfu_ghost_, page_id);
      auto it = ghost_map_.find(page_id);

      auto &frameStatus = it->second;
      frameStatus->arc_status_ = ArcStatus::MFU;
      frameStatus->frame_id_ = frame_id;
      frameStatus->evictable_ = false;
      alive_map_[frame_id] = frameStatus;

      mfu_.push_front(frame_id);

      mfu_ghost_.erase(ghost_item);
      ghost_map_.erase(it);
    }
  } else {
    // No hit in all caches, fresh fetch
    auto frameStatus = std::make_shared<FrameStatus>(page_id, frame_id, false, ArcStatus::MRU);

    if ((mru_.size() + mru_ghost_.size()) == replacer_size_) {

      page_id_t last_ghost = mru_ghost_.back();
      std::unordered_map<page_id_t, std::shared_ptr<FrameStatus>>::iterator it = ghost_map_.find(last_ghost);

      mru_ghost_.pop_back();
      if (it != ghost_map_.end()) {
        ghost_map_.erase(it);
      }
    } else if ((mru_.size() + mru_ghost_.size() + mfu_.size() + mfu_ghost_.size()) == replacer_size_ * 2) {
      page_id_t last_ghost = mfu_ghost_.back();
      std::unordered_map<page_id_t, std::shared_ptr<FrameStatus>>::iterator it = ghost_map_.find(last_ghost);

      mfu_ghost_.pop_back();
      if (it != ghost_map_.end()) {
        ghost_map_.erase(it);
      }
    }

    mru_.push_front(frame_id);
    alive_map_[frame_id] = frameStatus;
  }
}

void ArcReplacer::SetEvictable(frame_id_t frame_id, bool set_evictable) {
  const auto &it = alive_map_.find(frame_id);

  if (it != alive_map_.end()) {
    auto current_evictable_status = it->second->evictable_;

    // if the frame is in the alive map, it's evictable status accounts for the
    // current size. So they are 4 states
    // current state: false, future state: false
    // current state: false, future state: true
    // current state: true, futrue satate false
    // current state true, future state true

    // size only changes if the state we want to set in differs from the state it
    // was already in
    // current state: false, future state: true -> increase current size
    // current state: true, future state: false -> decrease current size

    if (!current_evictable_status && set_evictable) {
      curr_size_++;
    } else if (current_evictable_status && !set_evictable) {
      curr_size_--;
    }

    it->second->evictable_ = set_evictable;
  }
}

void ArcReplacer::Remove(frame_id_t frame_id) {
  auto it = alive_map_.find(frame_id);

  if (it != alive_map_.end()) {

    auto frame_status = it->second;

    if (!frame_status->evictable_) {
      throw std::runtime_error("Remove called on a non-evictable frame");
    }

    if (frame_status->arc_status_ == ArcStatus::MRU && contains(mru_, frame_id)) {
      mru_.remove(frame_id);
    } else if (contains(mfu_, frame_id)) {
      mfu_.remove(frame_id);
    }

    alive_map_.erase(it);
    curr_size_--;
  }
}

auto ArcReplacer::Size() -> size_t { return curr_size_; }

}

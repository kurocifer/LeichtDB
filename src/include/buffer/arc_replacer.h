#pragma once
#include <memory>
#include <optional>
#include <unordered_map>
#include <list>
#include <mutex>
#include <algorithm>
#include <iostream>

#include "common/config.h"
#include "common/macros.h"

namespace leichtdb {

enum class AccessType { Unknown = 0, Lookup, Scan, Index };

enum class ArcStatus { MRU, MFU, MRU_GHOST, MFU_GHOST };

struct FrameStatus {
  page_id_t page_id_;
  frame_id_t frame_id_;
  bool evictable_;
  ArcStatus arc_status_;
  FrameStatus(page_id_t pid, frame_id_t fid, bool ev, ArcStatus st)
      : page_id_(pid), frame_id_(fid), evictable_(ev), arc_status_(st) {}
};

class ArcReplacer {
 public:
  explicit ArcReplacer(size_t num_frames);

  DISALLOW_COPY_AND_MOVE(ArcReplacer);

  ~ArcReplacer() = default;

  auto Evict() -> std::optional<frame_id_t>;
  void RecordAccess(frame_id_t frame_id, page_id_t page_id, AccessType access_type = AccessType::Unknown);
  void SetEvictable(frame_id_t frame_id, bool set_evictable);
  void Remove(frame_id_t frame_id);
  auto Size() -> size_t;

 private:
  std::list<frame_id_t> mru_;
  std::list<frame_id_t> mfu_;
  std::list<page_id_t> mru_ghost_;
  std::list<page_id_t> mfu_ghost_;


  std::unordered_map<frame_id_t, std::shared_ptr<FrameStatus>> alive_map_;

  std::unordered_map<page_id_t, std::shared_ptr<FrameStatus>> ghost_map_;

  size_t curr_size_{0};
  size_t mru_target_size_{0};
  size_t replacer_size_;
  std::mutex latch_;

  template <typename T>
  auto contains(std::list<T> &list, const T &item) -> bool {
    return getItem(list, item) != list.end();
  }

  template <typename T>
  auto getItem(std::list<T> &list, const T &item) -> typename std::list<T>::iterator {
    return std::find(list.begin(), list.end(), item);
  }

  auto getEvictableFrame(const std::list<frame_id_t> &list) -> std::list<frame_id_t>::const_iterator {
    for (auto it = list.end(); it != list.begin();) {
      it--;

      if (alive_map_.at(*it)->evictable_) {
        return it;
      }
    }

    return list.end();
  }

  auto ghostify(const std::list<frame_id_t>::const_iterator frame_it, std::list<frame_id_t> &live_cache_src,
                std::list<page_id_t> &ghost_destination, ArcStatus arc_status) -> page_id_t {
    auto evicted = alive_map_[*frame_it];

    evicted->arc_status_ = arc_status;
    ghost_map_[evicted->page_id_] = evicted;
    ghost_destination.push_front(evicted->page_id_);

    live_cache_src.erase(frame_it);
    alive_map_.erase(evicted->frame_id_);
    curr_size_--;

    return evicted->frame_id_;
  }

  template <typename T>
  void print(std::list<T> list) {
    for (T value : list) {
      std::cout << value << std::endl;
    }
  }
};

}

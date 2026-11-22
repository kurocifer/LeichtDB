
#include "storage/page/page_guard.h"

namespace leichtdb {
  
ReadPageGuard::ReadPageGuard(page_id_t page_id, std::shared_ptr<FrameHeader> frame,
                             std::shared_ptr<ArcReplacer> replacer, std::shared_ptr<std::mutex> bpm_latch,
                             std::shared_ptr<DiskScheduler> disk_scheduler)
    : page_id_(page_id),
      frame_(std::move(frame)),
      replacer_(std::move(replacer)),
      bpm_latch_(std::move(bpm_latch)),
      disk_scheduler_(std::move(disk_scheduler)) {
  frame_->rwlatch_.lock_shared();  
                                   
  is_valid_ = true;
}
  
ReadPageGuard::ReadPageGuard(ReadPageGuard &&that) noexcept
    : page_id_(that.page_id_),
      frame_(std::move(that.frame_)),
      replacer_(std::move(that.replacer_)),
      bpm_latch_(std::move(that.bpm_latch_)),
      disk_scheduler_(std::move(that.disk_scheduler_)),
      is_valid_(that.is_valid_) {
  that.is_valid_ = false;
}
  
auto ReadPageGuard::operator=(ReadPageGuard &&that) noexcept -> ReadPageGuard & {
  if (this != &that) {
    Drop();
    page_id_ = that.page_id_;
    frame_ = std::move(that.frame_);
    replacer_ = std::move(that.replacer_);
    disk_scheduler_ = std::move(that.disk_scheduler_);
    bpm_latch_ = std::move(that.bpm_latch_);

    is_valid_ = that.is_valid_;
    that.is_valid_ = false;
  }
  return *this;
}


auto ReadPageGuard::GetPageId() const -> page_id_t {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid read page guard" << std::endl;
    exit(-1);
  }
  return page_id_;
}

auto ReadPageGuard::GetData() const -> const char * {
  
  if (!is_valid_) {
    std::cerr << "tried to use an invalid read page guard" << std::endl;
    exit(-1);
  }
  return frame_->GetData();
}

/**
 * @brief Returns whether the page is dirty (modified but not flushed to the disk).
 */
auto ReadPageGuard::IsDirty() const -> bool {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid read page guard" << std::endl;
    exit(-1);
  }
  return frame_->is_dirty_;
}

/**
 * @brief Flushes this page's data safely to disk.
 *
 * TODO(P1): Add implementation.
 */
void ReadPageGuard::Flush() {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid read page guard" << std::endl;
    exit(-1);
  }
  auto promise = disk_scheduler_->CreatePromise();
  auto future = promise.get_future();

  std::vector<DiskRequest> requests;
  requests.emplace_back(DiskRequest{true, frame_->GetDataMut(), page_id_, std::move(promise)});

  disk_scheduler_->Schedule(requests);
  future.get();  // wait for disk schedular to send write completion signal
  frame_->is_dirty_ = false;
}


void ReadPageGuard::Drop() {
  if (!is_valid_) {
    return;
  }

  is_valid_ = false;
  frame_->rwlatch_.unlock();
  frame_->rwlatch_.unlock_shared();

  // mark frame as evictable if this was the last reference
  {
    std::scoped_lock lock(*bpm_latch_);
    if (frame_->pin_count_.fetch_sub(1) == 1) {
      replacer_->SetEvictable(frame_->frame_id_, true);
    }
  }

  frame_ = nullptr;
  replacer_ = nullptr;
  bpm_latch_ = nullptr;
  disk_scheduler_ = nullptr;
}

/** @brief The destructor for `ReadPageGuard`. This destructor simply calls `Drop()`. */
ReadPageGuard::~ReadPageGuard() { Drop(); }
  
  
  /**** Write page guard ****/

WritePageGuard::WritePageGuard(page_id_t page_id, std::shared_ptr<FrameHeader> frame,
                               std::shared_ptr<ArcReplacer> replacer, std::shared_ptr<std::mutex> bpm_latch,
                               std::shared_ptr<DiskScheduler> disk_scheduler)
    : page_id_(page_id),
      frame_(std::move(frame)),
      replacer_(std::move(replacer)),
      bpm_latch_(std::move(bpm_latch)),
      disk_scheduler_(std::move(disk_scheduler)) {
  frame_->rwlatch_.lock();
  is_valid_ = true;
}
  

WritePageGuard::WritePageGuard(WritePageGuard &&that) noexcept
    : page_id_(that.page_id_),
      frame_(std::move(that.frame_)),
      replacer_(std::move(that.replacer_)),
      bpm_latch_(std::move(that.bpm_latch_)),
      disk_scheduler_(std::move(that.disk_scheduler_)),
      is_valid_(that.is_valid_) {
  that.is_valid_ = false;
}
  

auto WritePageGuard::operator=(WritePageGuard &&that) noexcept -> WritePageGuard & {
  if (this != &that) {
    Drop();
    page_id_ = that.page_id_;
    frame_ = std::move(that.frame_);
    replacer_ = std::move(that.replacer_);
    disk_scheduler_ = std::move(that.disk_scheduler_);
    bpm_latch_ = std::move(that.bpm_latch_);

    is_valid_ = that.is_valid_;
    that.is_valid_ = false;
  }
  return *this;
}

auto WritePageGuard::GetPageId() const -> page_id_t {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid write page guard" << std::endl;
    exit(-1);
  }
  return page_id_;
}

/**
 * @brief Gets a `const` pointer to the page of data this guard is protecting.
 */
auto WritePageGuard::GetData() const -> const char * {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid write page guard" << std::endl;
    exit(-1);
  }
  return frame_->GetData();
}

/**
 * @brief Gets a mutable pointer to the page of data this guard is protecting.
 */
auto WritePageGuard::GetDataMut() -> char * {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid write page guard" << std::endl;
    exit(-1);
  }

  frame_->is_dirty_ = true;
  return frame_->GetDataMut();
}

/**
 * @brief Returns whether the page is dirty (modified but not flushed to the disk).
 */
auto WritePageGuard::IsDirty() const -> bool {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid write page guard" << std::endl;
    exit(-1);
  }
  return frame_->is_dirty_;
}

/**
 * @brief Flushes this page's data safely to disk.
 *
 * TODO(P1): Add implementation.
 */
void WritePageGuard::Flush() {
  if (!is_valid_) {
    std::cerr << "tried to use an invalid write page guard" << std::endl;
    exit(-1);
  }

  // get a disk schedular promise
  auto promise = disk_scheduler_->CreatePromise();
  auto future = promise.get_future();

  std::vector<DiskRequest> requests;

  requests.emplace_back(DiskRequest{true, frame_->GetDataMut(), page_id_, std::move(promise)});

  disk_scheduler_->Schedule(requests);
  future.get();
  frame_->is_dirty_ = false;
}

void WritePageGuard::Drop() {
  if (!is_valid_) return;

  is_valid_ = false;
  frame_->rwlatch_.unlock();

  {
    std::scoped_lock lock(*bpm_latch_);
    if (frame_->pin_count_.fetch_sub(1) == 1) {
      replacer_->SetEvictable(frame_->frame_id_, true);
    }
  }

  frame_ = nullptr;
  replacer_ = nullptr;
  bpm_latch_ = nullptr;
  disk_scheduler_ = nullptr;
}

WritePageGuard::~WritePageGuard() { Drop(); }

}


#include "buffer/buffer_pool_manager.h"

#include "storage/disk/disk_schedular.h"
#include "storage/page/page_guard.h"

namespace leichtdb {

  /**
   * @brief Static helper function for reading or writing to disk
   */
  static void DiskIO(DiskScheduler &scheduler, bool is_write, char *data, page_id_t page_id) {
    auto promise = scheduler.CreatePromise();
    auto future = promise.get_future();

    std::vector<DiskRequest> requests;
    requests.emplace_back(DiskRequest{is_write, data, page_id, std::move(promise)});
    scheduler.Schedule(requests);

    // wait for IO operation to be complete before returning
    future.get();
  }


FrameHeader::FrameHeader(frame_id_t frame_id) : frame_id_(frame_id), data_(LEICHT_DB_PAGE_SIZE, 0) { Reset(); }

auto FrameHeader::GetData() const -> const char * { return data_.data(); }

auto FrameHeader::GetDataMut() -> char * { return data_.data(); }

void FrameHeader::Reset() {
  std::fill(data_.begin(), data_.end(), 0);
  pin_count_.store(0);
  is_dirty_ = false;
}


BufferPoolManager::BufferPoolManager(size_t num_frames, DiskManager *disk_manager)
    : num_frames_(num_frames),
      next_page_id_(0),
      bpm_latch_(std::make_shared<std::mutex>()),
      replacer_(std::make_shared<ArcReplacer>(num_frames)),
      disk_scheduler_(std::make_shared<DiskScheduler>(disk_manager)) {

  std::scoped_lock latch(*bpm_latch_);

  // Initialize the monotonically increasing counter at 0.
  next_page_id_.store(0);

  // Allocate all of the in-memory frames up front.
  frames_.reserve(num_frames_);

  // The page table should have exactly `num_frames_` slots, corresponding to exactly `num_frames_` frames.
  page_table_.reserve(num_frames_);

  // Initialize all of the frame headers, and fill the free frame list with all possible frame IDs (since all frames are
  // initially free).
  for (size_t i = 0; i < num_frames_; i++) {
    frames_.push_back(std::make_shared<FrameHeader>(i));
    free_frames_.push_back(static_cast<int>(i));
  }
}

BufferPoolManager::~BufferPoolManager() = default;

auto BufferPoolManager::Size() const -> size_t { return num_frames_; }

auto BufferPoolManager::NewPage() -> page_id_t {
  return next_page_id_.fetch_add(1);
}

auto BufferPoolManager::DeletePage(page_id_t page_id) -> bool {
  std::scoped_lock latch(*bpm_latch_);

  auto it = page_table_.find(page_id);
  if (it != page_table_.end()) {
    frame_id_t frame_id = it->second;
    auto &frame = frames_[frame_id];
    if (frame->pin_count_.load() > 0) {
      return false;
    }

    replacer_->Remove(frame_id);
    page_table_.erase(it);
    frame->Reset();
    frame->page_id = INVALID_PAGE_ID;
    free_frames_.push_back(frame_id);
  }

  disk_scheduler_->DeallocatePage(page_id);
  return true;
}

auto BufferPoolManager::CheckedWritePage(page_id_t page_id, AccessType access_type) -> std::optional<WritePageGuard> {
  // basically this guy should create a page guard for this page for write operation

  // first I need to load the page's data into a frame header and associate it to a frame
  auto frame = PinPage(page_id, access_type);

  if (frame == nullptr) {
    return std::nullopt;
  }

  return WritePageGuard(page_id, std::move(frame), replacer_, bpm_latch_, disk_scheduler_);
}

auto BufferPoolManager::CheckedReadPage(page_id_t page_id, AccessType access_type) -> std::optional<ReadPageGuard> {
  auto frame = PinPage(page_id, access_type);

  if (frame == nullptr) {
    return std::nullopt;
  }

  return ReadPageGuard(page_id, std::move(frame), replacer_, bpm_latch_, disk_scheduler_);
}

auto BufferPoolManager::WritePage(page_id_t page_id, AccessType access_type) -> WritePageGuard {
  auto guard_opt = CheckedWritePage(page_id, access_type);

  if (!guard_opt.has_value()) {
    std::cerr <<  "\n`CheckedWritePage` failed to bring in page " <<  page_id << std::endl;
    std::abort();
  }

  return std::move(guard_opt).value();
}

auto BufferPoolManager::ReadPage(page_id_t page_id, AccessType access_type) -> ReadPageGuard {
  auto guard_opt = CheckedReadPage(page_id, access_type);

  if (!guard_opt.has_value()) {

    std::cerr << "\n`CheckedReadPage` failed to bring in page " << page_id << std::endl;
    std::abort();
  }

  return std::move(guard_opt).value();
}

auto BufferPoolManager::FlushPageUnsafe(page_id_t page_id) -> bool {
  std::scoped_lock latch(*bpm_latch_);

  auto it = page_table_.find(page_id);
  if (it == page_table_.end()) {
    return false;
  }

  auto &frame = frames_[it->second];
  if (frame->is_dirty_) {
    DiskIO(*disk_scheduler_, true, frame->GetDataMut(), page_id);
    frame->is_dirty_ = false;
  }

  return true;
}

auto BufferPoolManager::FlushPage(page_id_t page_id) -> bool {
  // first acquire a latch in an inner scope to check if the page is not in memory
  {
    std::scoped_lock latch(*bpm_latch_);
    if (page_table_.find(page_id) == page_table_.end()) return false;
  }

  // release latch in the inner scope above so CheckedReadPae can be used without causing a deadlock
  auto guard = CheckedReadPage(page_id);
  if (!guard.has_value()) {
    return false;
  }

  if (guard->IsDirty()) {
    guard->Flush();
  }

  return true;
}

void BufferPoolManager::FlushAllPagesUnsafe() {
  std::scoped_lock latch(*bpm_latch_);

  for (auto &[page_id, frame_id] : page_table_) {
    auto &frame = frames_[frame_id];
    if (frame->is_dirty_) {
      DiskIO(*disk_scheduler_, true, frame->GetDataMut(), page_id);
      frame->is_dirty_ = false;
    }
  }
}


void BufferPoolManager::FlushAllPages() {
  std::vector<page_id_t> page_ids;

  {
    std::scoped_lock latch(*bpm_latch_);
    for (auto &[page_id, frame_id] : page_table_) {
      page_ids.push_back(page_id);
    }
  }

  for (auto page_id : page_ids) {
    FlushPage(page_id);
  }
}

auto BufferPoolManager::GetPinCount(page_id_t page_id) -> std::optional<size_t> {
  std::scoped_lock latch(*bpm_latch_);
  auto it = page_table_.find(page_id);
  if (it == page_table_.end()) {
    return std::nullopt;
  }

  return frames_[it->second]->pin_count_.load();
}

auto BufferPoolManager::PinPage(page_id_t page_id, AccessType access_type) -> std::shared_ptr<FrameHeader> {

  std::scoped_lock latch(*bpm_latch_);

  // page already in memory
  auto it = page_table_.find(page_id);
  if (it != page_table_.end()) {
    // get frame
    frame_id_t frame_id = it->second;
    auto frame = frames_[frame_id];

    // increment its pin count
    frame->pin_count_.fetch_add(1);

    // inform the arc replacer about its access
    replacer_->RecordAccess(frame_id, page_id, access_type);
    replacer_->SetEvictable(frame_id, false);

    return frame;
  }

  // frame not in memory, get one from free list or a victim from arc replacer
  frame_id_t frame_id;
  if (!free_frames_.empty()) {
    frame_id = free_frames_.front();
    free_frames_.pop_front();
  } else {
    auto victim = replacer_->Evict();
    if (!victim.has_value()) {
      return nullptr;
    }

    frame_id = *victim;
    auto &old_frame = frames_[frame_id];
    if (old_frame->is_dirty_) {
      DiskIO(*disk_scheduler_, true, old_frame->GetDataMut(), old_frame->page_id);
    }
    page_table_.erase(old_frame->page_id);
  }

  auto frame = frames_[frame_id];
  frame->Reset();

  DiskIO(*disk_scheduler_, false, frame->GetDataMut(), page_id);
  frame->page_id = page_id;
  frame->pin_count_.store(1);
  page_table_[page_id] = frame_id;
  replacer_->RecordAccess(frame_id, page_id, access_type);
  replacer_->SetEvictable(frame_id, false);
  return frame;
}

}  // namespace bustub

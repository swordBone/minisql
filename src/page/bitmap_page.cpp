#include "page/bitmap_page.h"

#include "glog/logging.h"

/**
 * TODO: Student Implement
 */
template <size_t PageSize>
bool BitmapPage<PageSize>::AllocatePage(uint32_t &page_offset) {
  if (page_allocated_ >= GetMaxSupportedSize()) {
    return false;
  }
  for (uint32_t i = next_free_page_; i < GetMaxSupportedSize(); i++) {
    if (IsPageFree(i)) {
      bytes[i / 8] |= (1U << (i % 8));
      page_offset = i;
      page_allocated_++;
      next_free_page_ = i + 1;
      while (next_free_page_ < GetMaxSupportedSize() && !IsPageFree(next_free_page_)) {
        next_free_page_++;
      }
      return true;
    }
  }
  for (uint32_t i = 0; i < next_free_page_; i++) {
    if (IsPageFree(i)) {
      bytes[i / 8] |= (1U << (i % 8));
      page_offset = i;
      page_allocated_++;
      next_free_page_ = i + 1;
      return true;
    }
  }
  return false;
}

/**
 * TODO: Student Implement
 */
template <size_t PageSize>
bool BitmapPage<PageSize>::DeAllocatePage(uint32_t page_offset) {
  if (page_offset >= GetMaxSupportedSize() || IsPageFree(page_offset)) {
    return false;
  }
  bytes[page_offset / 8] &= ~(1U << (page_offset % 8));
  page_allocated_--;
  if (page_offset < next_free_page_) {
    next_free_page_ = page_offset;
  }
  return true;
}

/**
 * TODO: Student Implement
 */
template <size_t PageSize>
bool BitmapPage<PageSize>::IsPageFree(uint32_t page_offset) const {
  if (page_offset >= GetMaxSupportedSize()) {
    return false;
  }
  return IsPageFreeLow(page_offset / 8, page_offset % 8);
}

template <size_t PageSize>
bool BitmapPage<PageSize>::IsPageFreeLow(uint32_t byte_index, uint8_t bit_index) const {
  return (bytes[byte_index] & (1U << bit_index)) == 0;
}

template class BitmapPage<64>;

template class BitmapPage<128>;

template class BitmapPage<256>;

template class BitmapPage<512>;

template class BitmapPage<1024>;

template class BitmapPage<2048>;

template class BitmapPage<4096>;

#include "index/index_iterator.h"

#include "index/basic_comparator.h"
#include "index/generic_key.h"

IndexIterator::IndexIterator() = default;

IndexIterator::IndexIterator(page_id_t page_id, BufferPoolManager *bpm, int index)
    : current_page_id(page_id), item_index(index), buffer_pool_manager(bpm) {
  page = reinterpret_cast<LeafPage *>(buffer_pool_manager->FetchPage(current_page_id)->GetData());
}

IndexIterator::IndexIterator(std::shared_ptr<std::vector<std::pair<std::vector<char>, RowId>>> items, int index)
    : current_page_id(items == nullptr || index >= static_cast<int>(items->size()) ? INVALID_PAGE_ID : 0),
      item_index(index),
      items_(std::move(items)) {}

IndexIterator::~IndexIterator() {
  if (current_page_id != INVALID_PAGE_ID)
    buffer_pool_manager->UnpinPage(current_page_id, false);
}

/**
 * TODO: Student Implement
 */
std::pair<GenericKey *, RowId> IndexIterator::operator*() {
  if (items_ != nullptr) {
    auto &item = items_->at(item_index);
    return {reinterpret_cast<GenericKey *>(item.first.data()), item.second};
  }
  return page->GetItem(item_index);
}

/**
 * TODO: Student Implement
 */
IndexIterator &IndexIterator::operator++() {
  if (items_ != nullptr) {
    item_index++;
    if (item_index >= static_cast<int>(items_->size())) {
      current_page_id = INVALID_PAGE_ID;
    }
    return *this;
  }
  item_index++;
  if (page != nullptr && item_index >= page->GetSize()) {
    page_id_t next_page_id = page->GetNextPageId();
    buffer_pool_manager->UnpinPage(current_page_id, false);
    if (next_page_id == INVALID_PAGE_ID) {
      current_page_id = INVALID_PAGE_ID;
      page = nullptr;
      item_index = 0;
    } else {
      current_page_id = next_page_id;
      page = reinterpret_cast<LeafPage *>(buffer_pool_manager->FetchPage(current_page_id)->GetData());
      item_index = 0;
    }
  }
  return *this;
}

bool IndexIterator::operator==(const IndexIterator &itr) const {
  if (current_page_id == INVALID_PAGE_ID && itr.current_page_id == INVALID_PAGE_ID) {
    return true;
  }
  return current_page_id == itr.current_page_id && item_index == itr.item_index;
}

bool IndexIterator::operator!=(const IndexIterator &itr) const {
  return !(*this == itr);
}

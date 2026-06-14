#include "storage/table_iterator.h"

#include "common/macros.h"
#include "storage/table_heap.h"

/**
 * TODO: Student Implement
 */
TableIterator::TableIterator(TableHeap *table_heap, RowId rid, Txn *txn)
    : table_heap_(table_heap), rid_(rid), txn_(txn) {
  if (table_heap_ != nullptr && !(rid_ == INVALID_ROWID)) {
    row_ = Row(rid_);
    table_heap_->GetTuple(&row_, txn_);
  }
}

TableIterator::TableIterator(const TableIterator &other)
    : table_heap_(other.table_heap_), rid_(other.rid_), txn_(other.txn_), row_(other.row_) {}

TableIterator::~TableIterator() {

}

bool TableIterator::operator==(const TableIterator &itr) const {
  return table_heap_ == itr.table_heap_ && rid_ == itr.rid_;
}

bool TableIterator::operator!=(const TableIterator &itr) const {
  return !(*this == itr);
}

const Row &TableIterator::operator*() {
  return row_;
}

Row *TableIterator::operator->() {
  return &row_;
}

TableIterator &TableIterator::operator=(const TableIterator &itr) noexcept {
  if (this != &itr) {
    table_heap_ = itr.table_heap_;
    rid_ = itr.rid_;
    txn_ = itr.txn_;
    row_ = itr.row_;
  }
  return *this;
}

// ++iter
TableIterator &TableIterator::operator++() {
  if (table_heap_ == nullptr || rid_ == INVALID_ROWID) {
    return *this;
  }
  auto page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(rid_.GetPageId()));
  if (page == nullptr) {
    rid_ = INVALID_ROWID;
    return *this;
  }
  RowId next_rid;
  bool found = page->GetNextTupleRid(rid_, &next_rid);
  page_id_t next_page_id = page->GetNextPageId();
  table_heap_->buffer_pool_manager_->UnpinPage(page->GetTablePageId(), false);
  while (!found && next_page_id != INVALID_PAGE_ID) {
    page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(next_page_id));
    if (page == nullptr) {
      break;
    }
    found = page->GetFirstTupleRid(&next_rid);
    next_page_id = page->GetNextPageId();
    table_heap_->buffer_pool_manager_->UnpinPage(page->GetTablePageId(), false);
  }
  if (!found) {
    rid_ = INVALID_ROWID;
    row_ = Row();
  } else {
    rid_ = next_rid;
    row_ = Row(rid_);
    table_heap_->GetTuple(&row_, txn_);
  }
  return *this;
}

// iter++
TableIterator TableIterator::operator++(int) {
  TableIterator old(*this);
  ++(*this);
  return old;
}

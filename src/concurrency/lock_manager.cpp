#include "concurrency/lock_manager.h"

#include <iostream>
#include <functional>
#include <thread>

#include "common/rowid.h"
#include "concurrency/txn.h"
#include "concurrency/txn_manager.h"

void LockManager::SetTxnMgr(TxnManager *txn_mgr) { txn_mgr_ = txn_mgr; }

/**
 * TODO: Student Implement
 */
bool LockManager::LockShared(Txn *txn, const RowId &rid) {
    if (txn->GetIsolationLevel() == IsolationLevel::kReadUncommitted) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockSharedOnReadUncommitted);
    }
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (txn->GetSharedLockSet().count(rid) || txn->GetExclusiveLockSet().count(rid)) {
        return true;
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kShared);
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    while (queue.is_writing_ || queue.is_upgrading_) {
        for (auto &req: queue.req_list_) {
            if (req.granted_ != LockMode::kNone) AddEdge(txn->GetTxnId(), req.txn_id_);
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        CheckAbort(txn, queue);
    }
    DeleteNode(txn->GetTxnId());
    iter->granted_ = LockMode::kShared;
    queue.sharing_cnt_++;
    txn->GetSharedLockSet().insert(rid);
    return true;
}

/**
 * TODO: Student Implement
 */
bool LockManager::LockExclusive(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (txn->GetExclusiveLockSet().count(rid)) {
        return true;
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kExclusive);
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    while (queue.is_writing_ || queue.sharing_cnt_ > 0) {
        for (auto &req: queue.req_list_) {
            if (req.granted_ != LockMode::kNone) AddEdge(txn->GetTxnId(), req.txn_id_);
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        CheckAbort(txn, queue);
    }
    DeleteNode(txn->GetTxnId());
    iter->granted_ = LockMode::kExclusive;
    queue.is_writing_ = true;
    txn->GetExclusiveLockSet().insert(rid);
    return true;
}

/**
 * TODO: Student Implement
 */
bool LockManager::LockUpgrade(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (!txn->GetSharedLockSet().count(rid)) {
        return LockExclusive(txn, rid);
    }
    if (queue.is_upgrading_) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kUpgradeConflict);
    }
    queue.is_upgrading_ = true;
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    iter->lock_mode_ = LockMode::kExclusive;
    iter->granted_ = LockMode::kNone;
    queue.sharing_cnt_--;
    txn->GetSharedLockSet().erase(rid);
    while (queue.is_writing_ || queue.sharing_cnt_ > 0) {
        for (auto &req: queue.req_list_) {
            if (req.txn_id_ != txn->GetTxnId() && req.granted_ != LockMode::kNone) AddEdge(txn->GetTxnId(), req.txn_id_);
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        CheckAbort(txn, queue);
    }
    DeleteNode(txn->GetTxnId());
    iter->granted_ = LockMode::kExclusive;
    queue.is_writing_ = true;
    queue.is_upgrading_ = false;
    txn->GetExclusiveLockSet().insert(rid);
    return true;
}

/**
 * TODO: Student Implement
 */
bool LockManager::Unlock(Txn *txn, const RowId &rid) {
    std::unique_lock<std::mutex> lock(latch_);
    auto table_it = lock_table_.find(rid);
    if (table_it == lock_table_.end()) return false;
    auto &queue = table_it->second;
    auto req_it = queue.req_list_iter_map_.find(txn->GetTxnId());
    if (req_it == queue.req_list_iter_map_.end()) return false;
    auto mode = req_it->second->granted_;
    if (mode == LockMode::kShared) {
        queue.sharing_cnt_--;
        txn->GetSharedLockSet().erase(rid);
    } else if (mode == LockMode::kExclusive) {
        queue.is_writing_ = false;
        txn->GetExclusiveLockSet().erase(rid);
    }
    if (txn->GetState() == TxnState::kGrowing) {
        txn->SetState(TxnState::kShrinking);
    }
    queue.EraseLockRequest(txn->GetTxnId());
    DeleteNode(txn->GetTxnId());
    queue.cv_.notify_all();
    return true;
}

/**
 * TODO: Student Implement
 */
void LockManager::LockPrepare(Txn *txn, const RowId &rid) {
    if (txn->GetState() == TxnState::kShrinking) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
    }
    if (txn->GetState() == TxnState::kAborted) {
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
    }
}

/**
 * TODO: Student Implement
 */
void LockManager::CheckAbort(Txn *txn, LockManager::LockRequestQueue &req_queue) {
    if (txn->GetState() == TxnState::kAborted) {
        req_queue.EraseLockRequest(txn->GetTxnId());
        DeleteNode(txn->GetTxnId());
        req_queue.is_upgrading_ = false;
        req_queue.cv_.notify_all();
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
    }
}

/**
 * TODO: Student Implement
 */
void LockManager::AddEdge(txn_id_t t1, txn_id_t t2) { waits_for_[t1].insert(t2); }

/**
 * TODO: Student Implement
 */
void LockManager::RemoveEdge(txn_id_t t1, txn_id_t t2) {
    auto it = waits_for_.find(t1);
    if (it == waits_for_.end()) return;
    it->second.erase(t2);
    if (it->second.empty()) waits_for_.erase(it);
}

/**
 * TODO: Student Implement
 */
bool LockManager::HasCycle(txn_id_t &newest_tid_in_cycle) {
    std::unordered_set<txn_id_t> visited;
    std::unordered_set<txn_id_t> in_stack;
    std::vector<txn_id_t> path;
    newest_tid_in_cycle = INVALID_TXN_ID;
    std::function<bool(txn_id_t)> dfs = [&](txn_id_t node) {
        visited.insert(node);
        in_stack.insert(node);
        path.push_back(node);
        auto it = waits_for_.find(node);
        if (it != waits_for_.end()) {
            for (auto next: it->second) {
                if (!visited.count(next)) {
                    if (dfs(next)) return true;
                } else if (in_stack.count(next)) {
                    newest_tid_in_cycle = next;
                    for (auto rit = path.rbegin(); rit != path.rend(); ++rit) {
                        newest_tid_in_cycle = std::max(newest_tid_in_cycle, *rit);
                        if (*rit == next) break;
                    }
                    return true;
                }
            }
        }
        path.pop_back();
        in_stack.erase(node);
        return false;
    };
    for (auto &entry: waits_for_) {
        if (!visited.count(entry.first) && dfs(entry.first)) return true;
    }
    return false;
}

void LockManager::DeleteNode(txn_id_t txn_id) {
    waits_for_.erase(txn_id);

    auto *txn = txn_mgr_->GetTransaction(txn_id);

    for (const auto &row_id: txn->GetSharedLockSet()) {
        for (const auto &lock_req: lock_table_[row_id].req_list_) {
            if (lock_req.granted_ == LockMode::kNone) {
                RemoveEdge(lock_req.txn_id_, txn_id);
            }
        }
    }

    for (const auto &row_id: txn->GetExclusiveLockSet()) {
        for (const auto &lock_req: lock_table_[row_id].req_list_) {
            if (lock_req.granted_ == LockMode::kNone) {
                RemoveEdge(lock_req.txn_id_, txn_id);
            }
        }
    }
}

/**
 * TODO: Student Implement
 */
void LockManager::RunCycleDetection() {
    while (enable_cycle_detection_) {
        std::this_thread::sleep_for(cycle_detection_interval_);
        std::unique_lock<std::mutex> lock(latch_);
        txn_id_t victim = INVALID_TXN_ID;
        while (HasCycle(victim)) {
            auto txn = txn_mgr_->GetTransaction(victim);
            if (txn != nullptr) txn->SetState(TxnState::kAborted);
            DeleteNode(victim);
            for (auto &entry: lock_table_) {
                entry.second.cv_.notify_all();
            }
            victim = INVALID_TXN_ID;
        }
    }
}

/**
 * TODO: Student Implement
 */
std::vector<std::pair<txn_id_t, txn_id_t>> LockManager::GetEdgeList() {
    std::vector<std::pair<txn_id_t, txn_id_t>> result;
    for (auto &entry: waits_for_) {
        for (auto to: entry.second) {
            result.emplace_back(entry.first, to);
        }
    }
    return result;
}

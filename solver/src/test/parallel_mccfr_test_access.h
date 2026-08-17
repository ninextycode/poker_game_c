#pragma once

#include "solver/mccfr/parallel_mccfr.h"

namespace hollow_mccfr {

struct ParallelHollowMCCFR::TestAccess {
    static BucketedCFRData& cfrData(ParallelHollowMCCFR& solver) {
        return *solver.cfr_data_;
    }

    static void resetStats(ParallelHollowMCCFR& solver) {
        solver.resetStats();
    }

    static void reduceDealOrder(ParallelHollowMCCFR& solver, size_t n_workers) {
        solver.mergeUpdatesSerialForTest(n_workers);
    }

    static const ParallelHollowMCCFR::Stats& stats(const ParallelHollowMCCFR& solver) {
        return solver.stats_;
    }

    static void resetGlobalTrainingIndex(ParallelHollowMCCFR& solver) {
        solver.global_training_index_ = 0;
    }

    static void reduceGrouped(ParallelHollowMCCFR& solver, size_t n_workers) {
        solver.mergeUpdatesGroupedSerialForTest(n_workers);
    }

    static vector<ParallelHollowMCCFRWorker>& workers(ParallelHollowMCCFR& solver) {
        return solver.workers_;
    }

    static size_t& globalTrainingIndex(ParallelHollowMCCFR& solver) {
        return solver.global_training_index_;
    }

    static void loadWorkerRecords(
        ParallelHollowMCCFRWorker& worker,
        const vector<UpdateRecord>& records
    ) {
        worker.update_records_ = records;
        worker.n_update_records_ = records.size();
        for (vector<uint32_t>& record_indices : worker.merge_group_record_indices_) {
            record_indices.clear();
        }
        if (worker.n_merge_groups_ != 0) {
            for (uint32_t record_idx = 0; record_idx < records.size(); ++record_idx) {
                size_t group_idx = ParallelHollowMCCFRWorker::getMergeGroupIndex(
                    records[record_idx], worker.n_merge_groups_
                );
                worker.merge_group_record_indices_[group_idx].push_back(record_idx);
            }
        }
    }

    static span<const UpdateRecord> workerRecords(const ParallelHollowMCCFRWorker& worker) {
        return worker.getUpdateRecords();
    }

    static size_t workerRecordCount(const ParallelHollowMCCFRWorker& worker) {
        return worker.n_update_records_;
    }

    static const vector<vector<uint32_t>>& workerMergeGroupIndices(
        const ParallelHollowMCCFRWorker& worker
    ) {
        return worker.merge_group_record_indices_;
    }

    static UpdateRecordPoolStats workerRecordPoolStats(
        const ParallelHollowMCCFRWorker& worker
    ) {
        return worker.getRecordPoolStats();
    }

    static size_t countPartitionedRecords(
        const ParallelHollowMCCFRWorker& worker,
        size_t n_merge_groups
    ) {
        size_t total = 0;
        for (size_t group_idx = 0; group_idx < n_merge_groups; ++group_idx) {
            total += worker.merge_group_record_indices_[group_idx].size();
        }
        return total;
    }
};

}  // namespace hollow_mccfr

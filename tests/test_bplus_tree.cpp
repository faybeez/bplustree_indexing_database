#include "storage_manager.hpp"
#include "bplus_tree.hpp"
#include <iostream>
#include <cassert>
#include <cmath>
#include <chrono>

int main() {
    try {
        std::cout << "--- Testing Phase 2: B+ Tree Indexing Component ---\n";

        const std::string tsv_path = "games.txt";
        const std::string data_disk_path = "test_bplus_data.bin";
        const std::string index_disk_path = "test_bplus_index.bin";

        // Remove old test files if present
        std::remove(data_disk_path.c_str());
        std::remove(index_disk_path.c_str());

        constexpr size_t B_SIZE = 400;
        StorageManager<B_SIZE> sm(data_disk_path);

        std::cout << "Step 1: Ingesting dataset into data storage...\n";
        auto indexed_records = sm.load_data(tsv_path);
        std::cout << "Successfully ingested " << sm.get_total_records() << " records.\n";
        std::cout << "Valid indexable records: " << indexed_records.size() << "\n";

        std::cout << "\nStep 2: Building on-disk B+ Tree (iterative insertion)...\n";
        auto t_start = std::chrono::high_resolution_clock::now();

        BPlusTree<B_SIZE> tree(index_disk_path);
        for (const auto& item : indexed_records) {
            tree.insert_key(item.second, item.first);
        }

        auto t_end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> build_time = t_end - t_start;
        std::cout << "B+ Tree successfully built in " << build_time.count() << " ms.\n";

        // Report Task 2 statistics
        tree.report_task_2_statistics();

        // Verification of Task 2 metrics
        std::cout << "Verifying Task 2 metrics...\n";
        std::cout << "Internal n: " << tree.get_internal_n() << "\n";
        std::cout << "Leaf n:     " << tree.get_leaf_n() << "\n";
        std::cout << "Total nodes in index file: " << tree.get_total_nodes() << "\n";
        std::cout << "Tree height: " << tree.get_tree_height() << "\n";

        assert(tree.get_internal_n() == 47);
        assert(tree.get_leaf_n() == 31);
        assert(tree.get_tree_height() >= 3);
        std::cout << "[PASS] Parameter n and Tree Height verified!\n";

        // Task 3 retrieval verification via B+ Tree
        std::cout << "\nStep 3: Verifying B+ Tree Retrieval (FG_PCT_home > 0.5)...\n";
        size_t index_nodes_accessed = 0;
        auto q_start = std::chrono::high_resolution_clock::now();

        std::vector<RecordID> matching_rids = tree.search_strictly_greater(0.5f, index_nodes_accessed);

        auto q_end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> q_time = q_end - q_start;

        std::cout << "Matching records retrieved: " << matching_rids.size() << "\n";
        std::cout << "Index nodes accessed:       " << index_nodes_accessed << "\n";
        std::cout << "Retrieval time:             " << q_time.count() << " ms\n";

        assert(matching_rids.size() == 6054);
        std::cout << "[PASS] Retrieved exactly 6,054 matching records!\n";

        // Fetch records from storage to compute average FG_PCT_home
        double sum_fg = 0.0;
        Record rec;
        for (const auto& rid : matching_rids) {
            bool ok = sm.read_record(rid, rec);
            assert(ok);
            sum_fg += rec.fg_pct_home;
        }
        double avg_fg = sum_fg / matching_rids.size();
        std::cout << "Average FG_PCT_home:        " << avg_fg << "\n";
        assert(std::abs(avg_fg - 0.536966) < 1e-4);
        std::cout << "[PASS] Average FG_PCT_home matches ground truth (0.536966) perfectly!\n";

        std::cout << "\nAll Phase 2 tests passed with 100% precision!\n";
    } catch (const std::exception& e) {
        std::cerr << "EXCEPTION: " << e.what() << "\n";
        return 1;
    }
    return 0;
}

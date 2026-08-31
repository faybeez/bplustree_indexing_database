#include "storage_manager.hpp"
#include <iostream>
#include <cassert>
#include <cmath>

int main() {
    try {
        std::cout << "--- Testing Phase 1: Storage Component ---\n";

        const std::string tsv_path = "games.txt";
        const std::string disk_path = "test_data_disk.bin";

        // Test with Block Size = 400
        constexpr size_t B_SIZE = 400;
        StorageManager<B_SIZE> sm(disk_path);

        std::cout << "Loading dataset from " << tsv_path << "...\n";
        auto indexed_records = sm.load_data(tsv_path);

        std::cout << "Dataset loaded successfully.\n";
        sm.report_task_1_statistics();

        std::cout << "Verifying statistics...\n";
        std::cout << "Total records: " << sm.get_total_records() << "\n";
        assert(sm.get_total_records() == 26651);
        std::cout << "[PASS] Total records == 26,651\n";

        std::cout << "Indexed records: " << indexed_records.size() << "\n";
        assert(indexed_records.size() == 26552);
        std::cout << "[PASS] Total valid indexable records == 26,552\n";

        std::cout << "Total blocks: " << sm.get_disk_manager()->get_total_blocks() << "\n";
        assert(sm.get_disk_manager()->get_total_blocks() == 2666);
        std::cout << "[PASS] Total blocks == 2,666\n";

        std::cout << "\nRunning Linear Scan Benchmark (threshold > 0.5)...\n";
        LinearScanResult scan_res = sm.linear_scan(0.5f);

        std::cout << "• Records scanned:      " << scan_res.total_records_scanned << "\n";
        std::cout << "• Records matching:     " << scan_res.matching_records_count << "\n";
        std::cout << "• Average FG_PCT_home:  " << scan_res.avg_fg_pct << "\n";
        std::cout << "• Blocks accessed:      " << scan_res.blocks_accessed << "\n";
        std::cout << "• Time elapsed:         " << scan_res.duration_ms << " ms\n";

        assert(scan_res.matching_records_count == 6054);
        assert(std::abs(scan_res.avg_fg_pct - 0.536966) < 1e-4);
        assert(scan_res.blocks_accessed == 2666);
        std::cout << "[PASS] Linear scan ground truth match: 6,054 records, avg 0.536966, 2,666 blocks accessed!\n";

        std::cout << "\nAll Phase 1 tests passed with 100% precision!\n";
    } catch (const std::exception& e) {
        std::cerr << "EXCEPTION CAUGHT: " << e.what() << "\n";
        return 1;
    } catch (...) {
        std::cerr << "UNKNOWN EXCEPTION CAUGHT!\n";
        return 1;
    }
    return 0;
}

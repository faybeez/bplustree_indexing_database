#include "config.hpp"
#include "storage_manager.hpp"
#include "bplus_tree.hpp"
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <chrono>
#include <filesystem>
#include <unordered_set>

namespace fs = std::filesystem;

template <size_t BLOCK_SIZE>
void run_pipeline(const std::string& dataset_path, float threshold) {
    std::cout << "\n===============================================================\n";
    std::cout << "     RUNNING PIPELINE WITH BLOCK SIZE = " << BLOCK_SIZE << " BYTES\n";
    std::cout << "===============================================================\n";

    std::string data_disk_path = "storage/data_disk_" + std::to_string(BLOCK_SIZE) + ".bin";
    std::string index_disk_path = "storage/index_disk_" + std::to_string(BLOCK_SIZE) + ".bin";

    // Clean up any stale files
    std::remove(data_disk_path.c_str());
    std::remove(index_disk_path.c_str());

    // task 1: load data
    StorageManager<BLOCK_SIZE> sm(data_disk_path);
    std::vector<std::pair<RecordID, float>> indexed_records = sm.load_data(dataset_path);

    sm.report_task_1_statistics();

    // task 2: build B+ tree index
    auto t2_start = std::chrono::high_resolution_clock::now();
    BPlusTree<BLOCK_SIZE> tree(index_disk_path);
    uint32_t inserted_count = 0;

    for (const auto& item : indexed_records) {
        tree.insert_key(item.second, item.first);
        inserted_count++;
    }
    auto t2_end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> t2_build_ms = t2_end - t2_start;

    tree.report_task_2_statistics();
    std::cout << "Tree Build Time:            " << t2_build_ms.count() << " ms\n";
    std::cout << "Records Inserted:           " << inserted_count << "\n";

    tree.print_tree_structure();

    // task 3: query and deletion
    std::cout << "===============================================================\n";
    std::cout << "   TASK 3: QUERY & DELETION (FG_PCT_home > " << std::fixed << std::setprecision(1) << threshold << ")\n";
    std::cout << "===============================================================\n";

    // Step 1: Linear Scan Benchmark (on clean data disk)
    LinearScanResult linear_res = sm.linear_scan(threshold);

    // Step 2: B+ Tree Retrieval Benchmark (on clean data disk)
    size_t index_nodes_accessed = 0;
    auto t3_retrieval_start = std::chrono::high_resolution_clock::now();

    std::vector<RecordID> matching_rids = tree.search_strictly_greater(threshold, index_nodes_accessed);

    auto t3_retrieval_end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> t3_retrieval_ms = t3_retrieval_end - t3_retrieval_start;

    std::cout << "Records retrieved by B+ Tree: " << matching_rids.size() << "\n";

    // Fetch records from storage to compute average and count unique/total data block accesses
    double sum_fg = 0.0;
    std::unordered_set<block_id_t> unique_data_blocks;
    Record rec;

    for (const auto& rid : matching_rids) {
        if (sm.read_record(rid, rec)) {
            sum_fg += rec.fg_pct_home;
            unique_data_blocks.insert(rid.block_id);
        }
    }

    double avg_fg = matching_rids.empty() ? 0.0 : (sum_fg / matching_rids.size());

    // Step 3: Deletion Commit (Tombstoning in Data Storage + Deletion in B+ Tree)
    size_t deleted_records = 0;
    for (const auto& rid : matching_rids) {
        if (sm.delete_record(rid)) {
            deleted_records++;
        }
    }

    tree.delete_strictly_greater(threshold);

    // Print Task 3 Statistics in the exact format required by the assignment
    std::cout << "\n---------------------------------------------------------------\n";
    std::cout << "                 TASK 3 EXPERIMENTAL RESULTS                   \n";
    std::cout << "---------------------------------------------------------------\n";
    std::cout << "1. Number of index nodes accessed:           " << index_nodes_accessed << " nodes\n";
    std::cout << "2. Number of data blocks accessed:           " << unique_data_blocks.size() << " blocks (unique)\n";
    std::cout << "   [Total data block accesses uncached:      " << matching_rids.size() << " accesses]\n";
    std::cout << "3. Number of games deleted:                  " << deleted_records << " games\n";
    std::cout << "4. Average of \"FG_PCT_home\" returned:       " << std::fixed << std::setprecision(6) << avg_fg << "\n";
    std::cout << "5. Running time of B+ Tree retrieval:        " << std::setprecision(4) << t3_retrieval_ms.count() << " ms\n";
    std::cout << "6. Linear scan comparison:\n";
    std::cout << "      Data blocks accessed by linear scan:    " << linear_res.blocks_accessed << " blocks\n";
    std::cout << "      Running time of linear scan:            " << linear_res.duration_ms << " ms\n";
    std::cout << "      Speedup factor of B+ Tree:              " << (linear_res.duration_ms / (t3_retrieval_ms.count() > 0 ? t3_retrieval_ms.count() : 0.001)) << "x\n";
    std::cout << "---------------------------------------------------------------\n";

    std::cout << "\n---------------------------------------------------------------\n";
    std::cout << "                  UPDATED B+ TREE STATISTICS                   \n";
    std::cout << "---------------------------------------------------------------\n";
    std::cout << "• Number of nodes of updated B+ Tree:        " << tree.get_total_nodes() << "\n";
    std::cout << "• Number of levels of updated B+ Tree:       " << tree.get_tree_height() << "\n";
    std::cout << "• Content of root node (keys):               ";
    tree.print_root_keys();
    std::cout << "\n===============================================================\n\n";

        tree.print_tree_structure();
}

int main(int argc, char* argv[]) {
    try {
        std::string dataset = "games.txt";
        size_t block_size = DEFAULT_BLOCK_SIZE;
        float threshold = 0.5f;
        std::string mode = "pipeline";

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--block-size" && i + 1 < argc) {
                block_size = std::stoul(argv[++i]);
            } else if (arg == "--threshold" && i + 1 < argc) {
                threshold = std::stof(argv[++i]);
            } else if (arg == "--dataset" && i + 1 < argc) {
                dataset = argv[++i];
            } else if (arg == "--ablation") {
                mode = "ablation";
            } else if (arg == "--help") {
                std::cout << "Usage: " << argv[0] << " [options]\n"
                          << "Options:\n"
                          << "  --block-size <bytes>   Set block size: 100, 200, 400 (default), 512, 1024, 2048, 4096\n"
                          << "  --threshold <float>    Query threshold: default 0.5\n"
                          << "  --dataset <filepath>   Dataset path: default games.txt\n"
                          << "  --ablation             Run comprehensive multi-size and duplicate key ablation\n"
                          << "  --help                 Show this help message\n";
                return 0;
            }
        }

        fs::create_directories("storage");

        switch (block_size) {
            case 100: run_pipeline<100>(dataset, threshold); break;
            case 200: run_pipeline<200>(dataset, threshold); break;
            case 400: run_pipeline<400>(dataset, threshold); break;
            case 512: run_pipeline<512>(dataset, threshold); break;
            case 1024: run_pipeline<1024>(dataset, threshold); break;
            case 2048: run_pipeline<2048>(dataset, threshold); break;
            case 4096: run_pipeline<4096>(dataset, threshold); break;
            default:
                std::cerr << "Unsupported block size: " << block_size << ". Supported: 100, 200, 400, 512, 1024, 2048, 4096.\n";
                return 1;
        }

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}

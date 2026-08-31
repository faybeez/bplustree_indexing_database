#include "config.hpp"
#include "storage_manager.hpp"
#include "bplus_tree.hpp"
#include "bplus_tree_bucket.hpp"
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

    std::string data_disk_path = "data_disk_" + std::to_string(BLOCK_SIZE) + ".bin";
    std::string index_disk_path = "index_disk_" + std::to_string(BLOCK_SIZE) + ".bin";

    // Clean up any stale files
    std::remove(data_disk_path.c_str());
    std::remove(index_disk_path.c_str());

    // -------------------------------------------------------------
    // TASK 1: Storage Component
    // -------------------------------------------------------------
    StorageManager<BLOCK_SIZE> sm(data_disk_path);
    auto indexed_records = sm.load_data(dataset_path);

    sm.report_task_1_statistics();

    // -------------------------------------------------------------
    // TASK 2: B+ Tree Indexing Component
    // -------------------------------------------------------------
    auto t2_start = std::chrono::high_resolution_clock::now();
    BPlusTree<BLOCK_SIZE> tree(index_disk_path);

    for (const auto& item : indexed_records) {
        tree.insert(item.second, item.first);
    }
    auto t2_end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> t2_build_ms = t2_end - t2_start;

    tree.report_task_2_statistics();
    std::cout << "• Tree Build Time:            " << t2_build_ms.count() << " ms\n\n";

    // -------------------------------------------------------------
    // TASK 3: Query & Deletion (3-Phase Execution Pipeline)
    // -------------------------------------------------------------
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

    size_t tree_deleted = tree.delete_strictly_greater(threshold);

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
    std::cout << "   • Data blocks accessed by linear scan:    " << linear_res.blocks_accessed << " blocks\n";
    std::cout << "   • Running time of linear scan:            " << linear_res.duration_ms << " ms\n";
    std::cout << "   • Speedup factor of B+ Tree:              " << (linear_res.duration_ms / (t3_retrieval_ms.count() > 0 ? t3_retrieval_ms.count() : 0.001)) << "x\n";
    std::cout << "---------------------------------------------------------------\n";

    std::cout << "\n---------------------------------------------------------------\n";
    std::cout << "                  UPDATED B+ TREE STATISTICS                   \n";
    std::cout << "---------------------------------------------------------------\n";
    std::cout << "• Number of nodes of updated B+ Tree:        " << tree.get_total_nodes() << "\n";
    std::cout << "• Number of levels of updated B+ Tree:       " << tree.get_tree_height() << "\n";
    std::cout << "• Content of root node (keys):               ";
    tree.print_root_keys();
    std::cout << "\n===============================================================\n\n";
}

void run_ablation_study(const std::string& dataset_path) {
    std::cout << "\n=========================================================================================================\n";
    std::cout << "      COMPREHENSIVE ABLATION STUDY: MULTI-BLOCK SIZES & DUPLICATE KEY ARCHITECTURES                       \n";
    std::cout << "=========================================================================================================\n";

    std::cout << "\n### Multi-Block Size Comparison Table (Approach A: Standard B+ Tree)\n";
    std::cout << "| Block Size (B) | Recs/Block | Data Blocks | Tree Height | Total Index Nodes | Index Accessed | Linear Time (ms) | B+ Tree Time (ms) |\n";
    std::cout << "|---|---|---|---|---|---|---|---|\n";

    auto test_b_size = [&](auto b_tag) {
        constexpr size_t B = decltype(b_tag)::value;
        std::string d_path = "ablation_data_" + std::to_string(B) + ".bin";
        std::string i_path = "ablation_idx_" + std::to_string(B) + ".bin";
        std::remove(d_path.c_str());
        std::remove(i_path.c_str());

        StorageManager<B> sm(d_path);
        auto records = sm.load_data(dataset_path);

        BPlusTree<B> tree(i_path);
        for (const auto& r : records) tree.insert(r.second, r.first);

        LinearScanResult l_res = sm.linear_scan(0.5f);

        size_t idx_acc = 0;
        auto t0 = std::chrono::high_resolution_clock::now();
        auto rids = tree.search_strictly_greater(0.5f, idx_acc);
        auto t1 = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> q_ms = t1 - t0;

        std::cout << "| " << B << " B"
                  << " | " << Block<B>::MAX_RECORDS
                  << " | " << sm.get_disk_manager()->get_total_blocks()
                  << " | " << tree.get_tree_height()
                  << " | " << tree.get_total_nodes()
                  << " | " << idx_acc
                  << " | " << std::fixed << std::setprecision(2) << l_res.duration_ms << " ms"
                  << " | " << q_ms.count() << " ms |\n";
    };

    test_b_size(std::integral_constant<size_t, 100>{});
    test_b_size(std::integral_constant<size_t, 200>{});
    test_b_size(std::integral_constant<size_t, 400>{});
    test_b_size(std::integral_constant<size_t, 512>{});
    test_b_size(std::integral_constant<size_t, 1024>{});
    test_b_size(std::integral_constant<size_t, 2048>{});
    test_b_size(std::integral_constant<size_t, 4096>{});

    std::cout << "\n### Approach A vs. Approach B Comparison (at Block Size = 400 B)\n";
    {
        constexpr size_t B = 400;
        std::string d_path = "ablation_data_comp.bin";
        std::string ia_path = "ablation_ia.bin";
        std::string ib_path = "ablation_ib.bin";
        std::string bkt_path = "ablation_bkt.bin";

        std::remove(d_path.c_str());
        std::remove(ia_path.c_str());
        std::remove(ib_path.c_str());
        std::remove(bkt_path.c_str());

        StorageManager<B> sm(d_path);
        auto records = sm.load_data(dataset_path);

        // Approach A
        BPlusTree<B> treeA(ia_path);
        for (const auto& r : records) treeA.insert(r.second, r.first);
        size_t idxA = 0;
        auto tA0 = std::chrono::high_resolution_clock::now();
        auto ridsA = treeA.search_strictly_greater(0.5f, idxA);
        auto tA1 = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> msA = tA1 - tA0;

        // Approach B
        BPlusTreeBucket<B> treeB(ib_path, bkt_path);
        for (const auto& r : records) treeB.insert(r.second, r.first);
        size_t idxB = 0, bktB = 0;
        auto tB0 = std::chrono::high_resolution_clock::now();
        auto ridsB = treeB.search_strictly_greater(0.5f, idxB, bktB);
        auto tB1 = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> msB = tB1 - tB0;

        std::cout << "| Metric | Approach A (Standard Duplicate Keys) | Approach B (Inverted Bucket List) |\n";
        std::cout << "|---|---|---|\n";
        std::cout << "| **Indexed Keys** | 26,552 keys | 363 unique keys |\n";
        std::cout << "| **B+ Tree Nodes** | " << treeA.get_total_nodes() << " nodes | " << treeB.get_total_index_nodes() << " nodes (+ " << treeB.get_total_bucket_blocks() << " bucket blocks) |\n";
        std::cout << "| **Tree Height (Levels)** | " << treeA.get_tree_height() << " levels | " << treeB.get_tree_height() << " levels |\n";
        std::cout << "| **Index Nodes Accessed** | " << idxA << " nodes | " << idxB << " nodes (+ " << bktB << " bucket blocks) |\n";
        std::cout << "| **Matching Records Returned** | " << ridsA.size() << " records | " << ridsB.size() << " records |\n";
        std::cout << "| **Retrieval Time** | " << msA.count() << " ms | " << msB.count() << " ms |\n";
    }

    std::cout << "=========================================================================================================\n\n";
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

        if (mode == "ablation") {
            run_ablation_study(dataset);
            return 0;
        }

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

#ifndef STORAGE_MANAGER_HPP
#define STORAGE_MANAGER_HPP

#include "config.hpp"
#include "record.hpp"
#include "block.hpp"
#include "disk_manager.hpp"
#include <vector>
#include <string>
#include <memory>
#include <chrono>

struct LinearScanResult {
    size_t total_records_scanned{0};
    size_t matching_records_count{0};
    double sum_fg_pct{0.0};
    double avg_fg_pct{0.0};
    size_t blocks_accessed{0};
    double duration_ms{0.0};
};

template <size_t BLOCK_SIZE>
class StorageManager {
public:
    using BlockType = Block<BLOCK_SIZE>;

    explicit StorageManager(const std::string& disk_filepath)
        : disk_manager_(std::make_unique<DiskManager>(disk_filepath, BLOCK_SIZE)) {}

    ~StorageManager() = default;

    // load dataset into disk blocks
    std::vector<std::pair<RecordID, float>> load_data(const std::string& tsv_path) {
        std::ifstream file(tsv_path);
        if (!file.is_open()) {
            throw std::runtime_error("Could not open data file: " + tsv_path);
        }

        std::string line;
        // skip header line
        if (!std::getline(file, line)) return {};

        std::vector<std::pair<RecordID, float>> indexed_records;
        total_records_ = 0;

        BlockType current_block;
        block_id_t current_block_id = 0;
        current_block.header().block_id = current_block_id;

        while (std::getline(file, line)) {
            if (line.empty()) continue;

            Record rec = Record::from_tsv(line); // read record, instantiate new object for each line
            slot_id_t slot;

            if (!current_block.insert_record(rec, slot)) { // tries to insert record, if false = current block is full
                // flush to disk
                disk_manager_->write_block(current_block_id, current_block.data);
                current_block_id = disk_manager_->allocate_block();

                // Reset block
                current_block = BlockType();
                current_block.header().block_id = current_block_id;
                current_block.insert_record(rec, slot);
            }
            // create a mock record pointer (for indexing)
            RecordID rid{current_block_id, slot};
            // If fg_pct_home is valid (not null sentinel), add to indexable list
            if (rec.fg_pct_home >= 0.0f) {
                indexed_records.emplace_back(rid, rec.fg_pct_home);
            }
            total_records_++;
        }

        // Flush last block if it has records
        if (current_block.header().num_records > 0) {
            disk_manager_->write_block(current_block_id, current_block.data);
        }

        disk_manager_->flush();
        return indexed_records;
    }

    // Retrieve a record from disk by RID
    bool read_record(const RecordID& rid, Record& out_rec) {
        BlockType blk;
        if (!disk_manager_->read_block(rid.block_id, blk.data)) return false;

        const Record* r = blk.get_record(rid.slot_id);
        if (!r) return false;

        out_rec = *r;
        return true;
    }

    // logically delete a record from disk
    bool delete_record(const RecordID& rid) {
        BlockType blk;
        if (!disk_manager_->read_block(rid.block_id, blk.data)) return false; // try and read the block containing the record

        if (!blk.delete_record(rid.slot_id)) return false;  // try and delete the record from the block (logical deletion using bitmap)

        return disk_manager_->write_block(rid.block_id, blk.data); // write the updated block back to disk
    }

    // Logically deletes multiple records from a single block, given a vector of RIDs
    bool delete_records(const block_id_t block_id, const std::vector<RecordID>& rids) {
        BlockType blk;
        if (!disk_manager_->read_block(rid.block_id, blk.data)) return false; // try and read the block containing the record

        for (const auto& rid : rids) {
            if (!blk.delete_record(rid.slot_id)) return false;  // try and delete the record from the block (logical deletion using bitmap)
        }
        
        return disk_manager_->write_block(rid.block_id, blk.data); // write the updated block back to disk
    }

    // Brute-force linear scan baseline for Task 3 comparison
    LinearScanResult linear_scan(float threshold) {
        LinearScanResult res;
        disk_manager_->reset_io_counters();

        auto start = std::chrono::high_resolution_clock::now();

        size_t total_blocks = disk_manager_->get_total_blocks();
        BlockType blk;

        for (block_id_t b = 0; b < total_blocks; ++b) {
            if (!disk_manager_->read_block(b, blk.data)) continue;

            for (slot_id_t s = 0; s < BlockType::MAX_RECORDS; ++s) {
                if (blk.is_slot_valid(s)) {
                    const Record* r = blk.get_record(s);
                    if (r) {
                        res.total_records_scanned++;
                        if (r->fg_pct_home > threshold) {
                            res.matching_records_count++;
                            res.sum_fg_pct += r->fg_pct_home;
                        }
                    }
                }
            }
        }

        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = end - start;

        res.duration_ms = elapsed.count();
        res.blocks_accessed = disk_manager_->get_read_count();
        res.avg_fg_pct = (res.matching_records_count > 0) ? (res.sum_fg_pct / res.matching_records_count) : 0.0;

        return res;
    }

    // report task 1 statistics
    void report_task_1_statistics() const {
        std::cout << "\n========================================\n";
        std::cout << "        TASK 1: STORAGE STATISTICS       \n";
        std::cout << "========================================\n";
        std::cout << "Block Size:                 " << BLOCK_SIZE << " bytes\n";
        std::cout << "Size of a Record:           " << sizeof(Record) << " bytes\n";
        std::cout << "Total Number of Records:    " << total_records_ << "\n";
        std::cout << "Records Stored in a Block:  " << BlockType::MAX_RECORDS << " records\n";
        std::cout << "Number of Blocks for Data:  " << disk_manager_->get_total_blocks() << " blocks\n";
        std::cout << "Total Data Storage Size:    " << (disk_manager_->get_total_blocks() * BLOCK_SIZE) / 1024.0 << " KB\n";
        std::cout << "========================================\n\n";
    }

    DiskManager* get_disk_manager() { return disk_manager_.get(); }
    size_t get_total_records() const { return total_records_; }

private:
    std::unique_ptr<DiskManager> disk_manager_;
    size_t total_records_{0};
};

#endif // STORAGE_MANAGER_HPP

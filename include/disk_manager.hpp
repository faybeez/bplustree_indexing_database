#ifndef DISK_MANAGER_HPP
#define DISK_MANAGER_HPP

#include "config.hpp"
#include <string>
#include <fstream>
#include <unordered_set>
#include <cstddef>

class DiskManager {
public:
    explicit DiskManager(const std::string& filepath, size_t block_size);
    ~DiskManager();

    // Prevent copy
    DiskManager(const DiskManager&) = delete;
    DiskManager& operator=(const DiskManager&) = delete;

    // Block I/O operations
    bool read_block(block_id_t block_id, void* buffer);
    bool write_block(block_id_t block_id, const void* buffer);
    block_id_t allocate_block(const void* initial_data = nullptr);

    // Metadata & I/O statistics
    size_t get_block_size() const { return block_size_; }
    size_t get_total_blocks() const { return total_blocks_; }
    
    size_t get_read_count() const { return read_io_count_; }
    size_t get_write_count() const { return write_io_count_; }
    size_t get_unique_blocks_accessed() const { return accessed_blocks_.size(); }
    const std::unordered_set<block_id_t>& get_accessed_blocks() const { return accessed_blocks_; }

    void reset_io_counters();

    // Snapshot management for fair benchmarks & TA demos
    bool create_backup(const std::string& backup_filepath);
    bool restore_backup(const std::string& backup_filepath);

    void flush();
    void close();

private:
    std::string filepath_;
    size_t block_size_;
    size_t total_blocks_{0};

    std::fstream file_;

    // Performance & I/O counters
    size_t read_io_count_{0};
    size_t write_io_count_{0};
    std::unordered_set<block_id_t> accessed_blocks_;
};

#endif // DISK_MANAGER_HPP

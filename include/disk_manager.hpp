#ifndef DISK_MANAGER_HPP
#define DISK_MANAGER_HPP

#include "config.hpp"
#include <string>
#include <fstream>
#include <unordered_set>
#include <cstddef>
#include <vector>

class DiskManager {
public:
    explicit DiskManager(const std::string& filepath, size_t block_size);

    ~DiskManager();

    DiskManager(const DiskManager&) = delete;
    DiskManager& operator=(const DiskManager&) = delete;

    bool read_block(block_id_t block_id, void *buffer);

    bool write_block(block_id_t block_id, const void* buffer);

    block_id_t allocate_block(const void* initial_data = nullptr);

    bool free_block(block_id_t block_id);

    bool is_block_free(block_id_t block_id) const
    {
        return free_blocks_.find(block_id) != free_blocks_.end();
    }

    size_t get_block_size() const
    {
        return block_size_;
    }

    // Physical number of block slots in file
    size_t get_total_blocks() const
    {
        return total_blocks_;
    }

    // Number of blocks currently in use
    size_t get_active_blocks() const
    {
        return total_blocks_ - free_blocks_.size();
    }

    size_t get_read_count() const
    {
        return read_io_count_;
    }

    size_t get_write_count() const
    {
        return write_io_count_;
    }

    size_t get_unique_blocks_accessed() const
    {
        return accessed_blocks_.size();
    }

    const std::unordered_set<block_id_t>& get_accessed_blocks() const
    {
        return accessed_blocks_;
    }

    void reset_io_counters();

    bool create_backup(const std::string& backup_filepath);
    bool restore_backup(const std::string& backup_filepath);
    bool configure_free_list(const std::string& filepath);
    bool save_free_list();
    bool load_free_list();

    void flush();
    void close();

private:
    std::string filepath_;
    std::string free_list_filepath_;
    bool free_list_enabled_{false};

    size_t block_size_;
    size_t total_blocks_{0};

    std::fstream file_;

    std::unordered_set<block_id_t> free_blocks_;

    size_t read_io_count_{0};
    size_t write_io_count_{0};

    std::unordered_set<block_id_t>
        accessed_blocks_;
};

#endif
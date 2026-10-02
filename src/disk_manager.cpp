#include "disk_manager.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
#include <filesystem>

namespace fs = std::filesystem;

DiskManager::DiskManager(const std::string& filepath, size_t block_size)
    : filepath_(filepath), block_size_(block_size) {
    
    // Open in binary read/write mode. If file doesn't exist, create it.
    file_.open(filepath_, std::ios::binary | std::ios::in | std::ios::out);
    if (!file_.is_open()) {
        // File doesn't exist; create with trunc then reopen in in|out
        file_.open(filepath_, std::ios::binary | std::ios::trunc | std::ios::out);
        file_.close();
        file_.open(filepath_, std::ios::binary | std::ios::in | std::ios::out);
    }

    if (!file_.is_open()) {
        throw std::runtime_error("Failed to open or create disk file: " + filepath_);
    }

    // Determine total blocks from file size
    file_.seekg(0, std::ios::end);
    std::streampos file_size = file_.tellg();
    total_blocks_ = (file_size > 0) ? (static_cast<size_t>(file_size) / block_size_) : 0;
}

DiskManager::~DiskManager() {
    close();
}

void DiskManager::close() {
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
}

void DiskManager::flush() {
    if (file_.is_open()) {
        file_.flush();
    }
}

// reads a block of data from the specified block id into the buffer
bool DiskManager::read_block(block_id_t block_id, void* buffer) {
    if (!file_.is_open() || block_id >= total_blocks_) {
        return false;
    }

    file_.seekg(static_cast<std::streamoff>(block_id) * block_size_, std::ios::beg);
    file_.read(reinterpret_cast<char*>(buffer), block_size_);

    // check if read was successful (read 1 block amount of bytes)
    if (file_.gcount() != static_cast<std::streamsize>(block_size_)) {
        file_.clear();
        return false;
    }

    read_io_count_++;
    accessed_blocks_.insert(block_id);
    return true;
}

// writes a block of data from the buffer to the specified block id
bool DiskManager::write_block(block_id_t block_id, const void* buffer) {
    if (!file_.is_open()) return false;

    // finds to the position of the start of the block id (block_id * block size)
    file_.seekp(static_cast<std::streamoff>(block_id) * block_size_, std::ios::beg);
    file_.write(reinterpret_cast<const char*>(buffer), block_size_);

    // check if write was successful
    if (!file_.good()) {
        file_.clear();
        return false;
    }

    write_io_count_++;
    accessed_blocks_.insert(block_id);

    if (block_id >= total_blocks_) {
        total_blocks_ = block_id + 1;
    }
    return true;
}

// allocates a new block on disk and returns its block id - with optional initial data write
block_id_t DiskManager::allocate_block(const void* initial_data) {
    block_id_t new_block_id = static_cast<block_id_t>(total_blocks_);
    
    if (initial_data) {
        write_block(new_block_id, initial_data);
    } else {
        std::vector<char> zero_buf(block_size_, 0);
        write_block(new_block_id, zero_buf.data());
    }

    return new_block_id;
}

void DiskManager::reset_io_counters() {
    read_io_count_ = 0;
    write_io_count_ = 0;
    accessed_blocks_.clear();
}

bool DiskManager::create_backup(const std::string& backup_filepath) {
    flush();
    try {
        fs::copy_file(filepath_, backup_filepath, fs::copy_options::overwrite_existing);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Backup failed: " << e.what() << "\n";
        return false;
    }
}

bool DiskManager::restore_backup(const std::string& backup_filepath) {
    close();
    try {
        fs::copy_file(backup_filepath, filepath_, fs::copy_options::overwrite_existing);
        
        file_.open(filepath_, std::ios::binary | std::ios::in | std::ios::out);
        file_.seekg(0, std::ios::end);
        std::streampos file_size = file_.tellg();
        total_blocks_ = (file_size > 0) ? (static_cast<size_t>(file_size) / block_size_) : 0;
        reset_io_counters();
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Restore failed: " << e.what() << "\n";
        return false;
    }
}

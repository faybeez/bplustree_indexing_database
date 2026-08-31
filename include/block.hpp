#ifndef BLOCK_HPP
#define BLOCK_HPP

#include "config.hpp"
#include "record.hpp"
#include <cstdint>
#include <cstring>
#include <cassert>

#pragma pack(push, 1)

// Block Header (8 bytes)
struct BlockHeader {
    uint16_t num_records{0}; // Active records in block
    uint16_t block_id{0};    // Logical block number
    uint32_t reserved{0};
};

#pragma pack(pop)

static_assert(sizeof(BlockHeader) == 8, "BlockHeader must be exactly 8 bytes");

// Exact BLOCK_SIZE on-disk block layout supporting any block size up to 4096+ bytes
template <size_t BLOCK_SIZE>
struct Block {
    static constexpr size_t HEADER_SIZE = sizeof(BlockHeader);
    static constexpr size_t RECORD_SIZE = sizeof(Record);
    
    // First estimate capacity
    static constexpr size_t RAW_MAX = (BLOCK_SIZE >= HEADER_SIZE + RECORD_SIZE) 
                                    ? ((BLOCK_SIZE - HEADER_SIZE) / RECORD_SIZE) 
                                    : 0;

    // Bitmap bytes required to track RAW_MAX records (1 bit per record)
    static constexpr size_t BITMAP_BYTES = (RAW_MAX + 7) / 8;

    // True MAX_RECORDS accounting for bitmap size inside the header area
    static constexpr size_t MAX_RECORDS = (BLOCK_SIZE >= HEADER_SIZE + BITMAP_BYTES + RECORD_SIZE)
                                        ? ((BLOCK_SIZE - HEADER_SIZE - BITMAP_BYTES) / RECORD_SIZE)
                                        : 0;

    static constexpr size_t ACTUAL_BITMAP_BYTES = (MAX_RECORDS + 7) / 8;
    static constexpr size_t DATA_OFFSET = HEADER_SIZE + ACTUAL_BITMAP_BYTES;

    alignas(4) uint8_t data[BLOCK_SIZE];

    Block() {
        std::memset(data, 0, BLOCK_SIZE);
    }

    BlockHeader& header() {
        return *reinterpret_cast<BlockHeader*>(data);
    }

    const BlockHeader& header() const {
        return *reinterpret_cast<const BlockHeader*>(data);
    }

    uint8_t* bitmap() {
        return data + HEADER_SIZE;
    }

    const uint8_t* bitmap() const {
        return data + HEADER_SIZE;
    }

    Record* records() {
        return reinterpret_cast<Record*>(data + DATA_OFFSET);
    }

    const Record* records() const {
        return reinterpret_cast<const Record*>(data + DATA_OFFSET);
    }

    bool is_full() const {
        return header().num_records >= MAX_RECORDS;
    }

    bool is_slot_valid(slot_id_t slot) const {
        if (slot >= MAX_RECORDS) return false;
        return (bitmap()[slot / 8] & (1U << (slot % 8))) != 0;
    }

    // Insert record into first available slot
    bool insert_record(const Record& rec, slot_id_t& out_slot) {
        if (is_full()) return false;

        for (slot_id_t i = 0; i < MAX_RECORDS; ++i) {
            if (!is_slot_valid(i)) {
                records()[i] = rec;
                bitmap()[i / 8] |= (1U << (i % 8));
                header().num_records++;
                out_slot = i;
                return true;
            }
        }
        return false;
    }

    // Logical deletion via tombstone bit
    bool delete_record(slot_id_t slot) {
        if (!is_slot_valid(slot)) return false;

        bitmap()[slot / 8] &= ~(1U << (slot % 8));
        header().num_records--;
        return true;
    }

    const Record* get_record(slot_id_t slot) const {
        if (!is_slot_valid(slot)) return nullptr;
        return &records()[slot];
    }
};

// Compile-time verification of exact block sizing across all scales
static_assert(sizeof(Block<100>) == 100, "Block<100> must be 100 bytes");
static_assert(sizeof(Block<200>) == 200, "Block<200> must be 200 bytes");
static_assert(sizeof(Block<400>) == 400, "Block<400> must be 400 bytes");
static_assert(sizeof(Block<512>) == 512, "Block<512> must be 512 bytes");
static_assert(sizeof(Block<1024>) == 1024, "Block<1024> must be 1024 bytes");
static_assert(sizeof(Block<2048>) == 2048, "Block<2048> must be 2048 bytes");
static_assert(sizeof(Block<4096>) == 4096, "Block<4096> must be 4096 bytes");

#endif // BLOCK_HPP

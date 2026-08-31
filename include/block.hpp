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
    uint32_t slot_bitmap{0}; // Bit i = 1 if slot i is active, 0 if empty/deleted
};

#pragma pack(pop)

static_assert(sizeof(BlockHeader) == 8, "BlockHeader must be exactly 8 bytes");

// Exact BLOCK_SIZE on-disk block layout
template <size_t BLOCK_SIZE>
struct Block {
    static constexpr size_t HEADER_SIZE = sizeof(BlockHeader);
    static constexpr size_t RECORD_SIZE = sizeof(Record);
    static constexpr size_t MAX_RECORDS = (BLOCK_SIZE >= HEADER_SIZE + RECORD_SIZE) 
                                        ? ((BLOCK_SIZE - HEADER_SIZE) / RECORD_SIZE) 
                                        : 0;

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

    Record* records() {
        return reinterpret_cast<Record*>(data + HEADER_SIZE);
    }

    const Record* records() const {
        return reinterpret_cast<const Record*>(data + HEADER_SIZE);
    }

    bool is_full() const {
        return header().num_records >= MAX_RECORDS;
    }

    bool is_slot_valid(slot_id_t slot) const {
        if (slot >= MAX_RECORDS) return false;
        return (header().slot_bitmap & (1U << slot)) != 0;
    }

    // Insert record into first available slot
    bool insert_record(const Record& rec, slot_id_t& out_slot) {
        if (is_full()) return false;

        for (slot_id_t i = 0; i < MAX_RECORDS; ++i) {
            if (!is_slot_valid(i)) {
                records()[i] = rec;
                header().slot_bitmap |= (1U << i);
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

        header().slot_bitmap &= ~(1U << slot);
        header().num_records--;
        return true;
    }

    const Record* get_record(slot_id_t slot) const {
        if (!is_slot_valid(slot)) return nullptr;
        return &records()[slot];
    }
};

// Compile-time verification of exact block sizing
static_assert(sizeof(Block<100>) == 100, "Block<100> must be exactly 100 bytes");
static_assert(sizeof(Block<200>) == 200, "Block<200> must be exactly 200 bytes");
static_assert(sizeof(Block<400>) == 400, "Block<400> must be exactly 400 bytes");
static_assert(sizeof(Block<512>) == 512, "Block<512> must be exactly 512 bytes");

#endif // BLOCK_HPP

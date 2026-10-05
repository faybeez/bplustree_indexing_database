#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <cstdint>
#include <cstddef>
#include <iostream>

// Standard type definitions for DBMS components
using block_id_t = uint32_t; // 4 bytes
using slot_id_t  = uint16_t; // 2 bytes
using index_key_t      = float;

// Sentinel values
constexpr block_id_t INVALID_BLOCK_ID = static_cast<block_id_t>(-1);
constexpr slot_id_t  INVALID_SLOT_ID  = static_cast<slot_id_t>(-1);
constexpr int16_t    NULL_INT16       = -1;
constexpr float      NULL_FLOAT       = -1.0f;

// Record Pointer (RID) pointing to a physical slot on simulated disk
struct RecordID { // 8 bytes total
    block_id_t block_id{INVALID_BLOCK_ID};
    slot_id_t  slot_id{INVALID_SLOT_ID};
    int16_t    padding{0}; // 2 bytes padding for alignment

    bool is_valid() const {
        return block_id != INVALID_BLOCK_ID && slot_id != INVALID_SLOT_ID;
    }

    bool operator==(const RecordID& other) const {
        return block_id == other.block_id && slot_id == other.slot_id;
    }

    bool operator!=(const RecordID& other) const {
        return !(*this == other);
    } 
};

// default simulated disk parameters
constexpr size_t DEFAULT_BLOCK_SIZE = 1024; // default block size if not specified

#endif // CONFIG_HPP

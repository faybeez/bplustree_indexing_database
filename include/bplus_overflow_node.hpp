#ifndef BPLUS_OVERFLOW_NODE_HPP
#define BPLUS_OVERFLOW_NODE_HPP

#include "config.hpp"
#include <cstdint>
#include <cstring>
#include <algorithm>

#pragma pack(push, 1)

// Node Header (12 bytes)
struct OverflowNodeHeader
{
    uint32_t num_children{0};               // 4 bytes - Current number of valid children
    block_id_t block_id{INVALID_BLOCK_ID};  // 4 bytes - Physical block id on disk
    block_id_t parent_id{INVALID_BLOCK_ID}; // 4 bytes - Parent block id
    block_id_t next_leaf{INVALID_BLOCK_ID}; // 4 bytes - next overflow node (if needed)
};

#pragma pack(pop)

static_assert(sizeof(OverflowNodeHeader) == 16, "OverflowNodeHeader must be 16 bytes");

template <size_t BLOCK_SIZE>
struct OverflowNode
{
    static constexpr size_t HEADER_SIZE = sizeof(OverflowNodeHeader);

    // node capacity:
    // Header(12) + n * sizeof(index_key_t) + (n+1) * sizeof(RecordID) <= BLOCK_SIZE
    static constexpr size_t N = (BLOCK_SIZE - HEADER_SIZE) / (sizeof(RecordID));

    alignas(4) uint8_t data[BLOCK_SIZE]; // aligns to 4 bytes

    OverflowNode()
    {
        std::memset(data, 0, BLOCK_SIZE);
    }

    OverflowNodeHeader &header()
    {
        return *reinterpret_cast<OverflowNodeHeader *>(data);
    }

    const OverflowNodeHeader &header() const
    {
        return *reinterpret_cast<const OverflowNodeHeader *>(data);
    }

    uint16_t num_children() const { return header().num_children; }
    block_id_t block_id() const { return header().block_id; }
    block_id_t parent_id() const { return header().parent_id; }
    block_id_t next_leaf() const { return header().next_leaf; }

    void set_num_children(uint16_t n) { header().num_children = n; }
    void set_block_id(block_id_t bid) { header().block_id = bid; }
    void set_parent_id(block_id_t pid) { header().parent_id = pid; }
    void set_next_leaf(block_id_t next) { header().next_leaf = next; }

    // gets the pointer to the array of rids
    RecordID *rids()
    {
        return reinterpret_cast<RecordID *>(data + HEADER_SIZE);
    }
    const RecordID *rids() const
    {
        return reinterpret_cast<const RecordID *>(data + HEADER_SIZE);
    }

    bool insert_rid(RecordID rid) {
        uint16_t num_children = this->num_children();
        
        if (num_children >= N) {
            return false; // node is full
        }
        
        RecordID *rids_array = this->rids();

        rids_array[num_children] = rid;
        this->set_num_children(num_children + 1);
        return true;
    }

    bool delete_rid(RecordID rid) {
        RecordID *rids_array = this->rids();
        uint16_t num_children = this->num_children();

        for (size_t i = 0; i < num_children; ++i) {
            if (rids_array[i] == rid) {
                rids_array[i] = rids_array[num_children - 1]; // Replace with last rid, since not sorted
                this->set_num_children(num_children - 1);
                return true;
            }
        }
        return false;
    }
};

#endif // BPLUS_OVERFLOW_NODE_HPP

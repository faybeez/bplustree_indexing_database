#ifndef BPLUS_NODE_HPP
#define BPLUS_NODE_HPP

#include "config.hpp"
#include <cstdint>
#include <cstring>
#include <algorithm>

#pragma pack(push, 1)

// Node Header (16 bytes)
struct NodeHeader {
    uint8_t    is_leaf{0};          // 1 if leaf node, 0 if internal node
    uint8_t    pad{0};
    uint16_t   num_keys{0};         // Current number of valid keys
    block_id_t block_id{INVALID_BLOCK_ID}; // Physical block id on disk
    block_id_t parent_id{INVALID_BLOCK_ID};// Parent block id
    uint32_t   reserved{0};
};

#pragma pack(pop)

static_assert(sizeof(NodeHeader) == 16, "NodeHeader must be 16 bytes");

// Binary on-disk node layout for arbitrary BLOCK_SIZE
template <size_t BLOCK_SIZE>
struct BPlusNode {
    static constexpr size_t HEADER_SIZE = sizeof(NodeHeader);

    // Internal node capacity:
    // Header(16) + n * sizeof(key_t) + (n + 1) * sizeof(block_id_t) <= BLOCK_SIZE
    // 16 + 4n + 4n + 4 = 8n + 20 <= BLOCK_SIZE => n <= (BLOCK_SIZE - 20) / 8
    static constexpr size_t INTERNAL_N = (BLOCK_SIZE >= 28) ? ((BLOCK_SIZE - 20) / 8) : 1;

    // Leaf node capacity:
    // Header(16) + SiblingPtrs(8) + n * sizeof(key_t) + n * sizeof(RecordID) <= BLOCK_SIZE
    // 24 + 4n + 8n = 12n + 24 <= BLOCK_SIZE => n <= (BLOCK_SIZE - 24) / 12
    static constexpr size_t LEAF_N = (BLOCK_SIZE >= 36) ? ((BLOCK_SIZE - 24) / 12) : 1;

    alignas(4) uint8_t data[BLOCK_SIZE];

    BPlusNode() {
        std::memset(data, 0, BLOCK_SIZE);
    }

    NodeHeader& header() {
        return *reinterpret_cast<NodeHeader*>(data);
    }

    const NodeHeader& header() const {
        return *reinterpret_cast<const NodeHeader*>(data);
    }

    bool is_leaf() const { return header().is_leaf == 1; }
    uint16_t num_keys() const { return header().num_keys; }
    block_id_t block_id() const { return header().block_id; }
    block_id_t parent_id() const { return header().parent_id; }

    void set_leaf(bool leaf) { header().is_leaf = leaf ? 1 : 0; }
    void set_num_keys(uint16_t n) { header().num_keys = n; }
    void set_block_id(block_id_t bid) { header().block_id = bid; }
    void set_parent_id(block_id_t pid) { header().parent_id = pid; }

    // --- Internal Node Memory Accessors ---
    key_t* internal_keys() {
        return reinterpret_cast<key_t*>(data + HEADER_SIZE);
    }
    const key_t* internal_keys() const {
        return reinterpret_cast<const key_t*>(data + HEADER_SIZE);
    }

    block_id_t* internal_children() {
        return reinterpret_cast<block_id_t*>(data + HEADER_SIZE + (INTERNAL_N * sizeof(key_t)));
    }
    const block_id_t* internal_children() const {
        return reinterpret_cast<const block_id_t*>(data + HEADER_SIZE + (INTERNAL_N * sizeof(key_t)));
    }

    // --- Leaf Node Memory Accessors ---
    block_id_t& next_leaf() {
        return *reinterpret_cast<block_id_t*>(data + HEADER_SIZE);
    }
    const block_id_t& next_leaf() const {
        return *reinterpret_cast<const block_id_t*>(data + HEADER_SIZE);
    }

    block_id_t& prev_leaf() {
        return *reinterpret_cast<block_id_t*>(data + HEADER_SIZE + sizeof(block_id_t));
    }
    const block_id_t& prev_leaf() const {
        return *reinterpret_cast<const block_id_t*>(data + HEADER_SIZE + sizeof(block_id_t));
    }

    key_t* leaf_keys() {
        return reinterpret_cast<key_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t));
    }
    const key_t* leaf_keys() const {
        return reinterpret_cast<const key_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t));
    }

    RecordID* leaf_rids() {
        return reinterpret_cast<RecordID*>(data + HEADER_SIZE + 2 * sizeof(block_id_t) + (LEAF_N * sizeof(key_t)));
    }
    const RecordID* leaf_rids() const {
        return reinterpret_cast<const RecordID*>(data + HEADER_SIZE + 2 * sizeof(block_id_t) + (LEAF_N * sizeof(key_t)));
    }
};

// Size assertions for node blocks
static_assert(sizeof(BPlusNode<100>) == 100, "BPlusNode<100> must be 100 bytes");
static_assert(sizeof(BPlusNode<200>) == 200, "BPlusNode<200> must be 200 bytes");
static_assert(sizeof(BPlusNode<400>) == 400, "BPlusNode<400> must be 400 bytes");
static_assert(sizeof(BPlusNode<512>) == 512, "BPlusNode<512> must be 512 bytes");

#endif // BPLUS_NODE_HPP

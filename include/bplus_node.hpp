#ifndef BPLUS_NODE_HPP
#define BPLUS_NODE_HPP

#include "config.hpp"
#include <cstdint>
#include <cstring>
#include <algorithm>

#pragma pack(push, 1)

// Node Header (12 bytes)
struct NodeHeader
{
    uint8_t is_leaf{0};                     // 1 byte - 1 if leaf node, 0 if internal node
    uint8_t is_root{0};                     // 1 byte - 1 if root
    uint16_t num_keys{0};                   // 2 bytes - Current number of valid keys
    block_id_t block_id{INVALID_BLOCK_ID};  // 4 bytes - Physical block id on disk
    block_id_t parent_id{INVALID_BLOCK_ID}; // 4 bytes - Parent block id
};

#pragma pack(pop)

static_assert(sizeof(NodeHeader) == 12, "NodeHeader must be 12 bytes");

template <size_t BLOCK_SIZE>
struct BPlusNode
{
    static constexpr size_t HEADER_SIZE = sizeof(NodeHeader);

    // internal node capacity:
    // block size has to be at least: 1 node header + 1 key + 2 pointers
    static_assert(BLOCK_SIZE >= HEADER_SIZE + sizeof(index_key_t) + 2 * sizeof(RecordID), "Block size too small for BPlusNode.");

    // internal node capacity:
    // Header(12) + n * sizeof(index_key_t) + (n+1) * sizeof(RecordID) <= BLOCK_SIZE
    static constexpr size_t INTERNAL_N = (BLOCK_SIZE - HEADER_SIZE - sizeof(RecordID)) / (sizeof(index_key_t) + sizeof(RecordID));

    // leaf node capacity:
    // Header(12) + ptr to next leaf(sizeof(block_id_t)) + n * sizeof(index_key_t) + n * sizeof(RecordID) <= BLOCK_SIZE
    static constexpr size_t LEAF_N = (BLOCK_SIZE - HEADER_SIZE - sizeof(block_id_t)) / (sizeof(index_key_t) + sizeof(RecordID));

    alignas(4) uint8_t data[BLOCK_SIZE]; // aligns to 4 bytes

    BPlusNode()
    {
        std::memset(data, 0, BLOCK_SIZE);
    }

    NodeHeader &header()
    {
        return *reinterpret_cast<NodeHeader *>(data);
    }

    const NodeHeader &header() const
    {
        return *reinterpret_cast<const NodeHeader *>(data);
    }

    bool is_leaf() const { return header().is_leaf == 1; }
    bool is_root() const { return header().is_root == 1; }
    uint16_t num_keys() const { return header().num_keys; }
    block_id_t block_id() const { return header().block_id; }
    block_id_t parent_id() const { return header().parent_id; }

    void set_leaf(bool leaf) { header().is_leaf = leaf; }
    void set_root(bool root) { header().is_root = root; }
    void set_num_keys(uint16_t n) { header().num_keys = n; }
    void set_block_id(block_id_t bid) { header().block_id = bid; }
    void set_parent_id(block_id_t pid) { header().parent_id = pid; }

    // gets the pointer to the array of keys (internal node)
    index_key_t *internal_keys()
    {
        return reinterpret_cast<index_key_t *>(data + HEADER_SIZE);
    }
    const index_key_t *internal_keys() const
    {
        return reinterpret_cast<const index_key_t *>(data + HEADER_SIZE);
    }

    // gets the pointer to the array of pointers to child nodes (internal node)
    block_id_t *internal_children()
    {
        return reinterpret_cast<block_id_t *>(data + HEADER_SIZE + (INTERNAL_N * sizeof(index_key_t)));
    }
    const block_id_t *internal_children() const
    {
        return reinterpret_cast<const block_id_t *>(data + HEADER_SIZE + (INTERNAL_N * sizeof(index_key_t)));
    }

    // gets the pointer to the next leaf
    block_id_t &next_leaf()
    {
        return *reinterpret_cast<block_id_t *>(data + HEADER_SIZE);
    }
    const block_id_t &next_leaf() const
    {
        return *reinterpret_cast<const block_id_t *>(data + HEADER_SIZE);
    }

    // gets the pointer to the array of keys (leaf node)
    index_key_t *leaf_keys()
    {
        return reinterpret_cast<index_key_t *>(data + HEADER_SIZE + sizeof(block_id_t));
    }
    const index_key_t *leaf_keys() const
    {
        return reinterpret_cast<const index_key_t *>(data + HEADER_SIZE + sizeof(block_id_t));
    }

    // gets the pointer to the array of pointers to records (leaf node)
    RecordID *leaf_rids()
    {
        return reinterpret_cast<RecordID *>(data + HEADER_SIZE + sizeof(block_id_t) + (LEAF_N * sizeof(index_key_t)));
    }
    const RecordID *leaf_rids() const
    {
        return reinterpret_cast<const RecordID *>(data + HEADER_SIZE + sizeof(block_id_t) + (LEAF_N * sizeof(index_key_t)));
    }

    void print_node_info() const
    {
        std::cout << "Node Info:\n";
        std::cout << "  Block ID: " << block_id() << "\n";
        std::cout << "  Parent ID: " << parent_id() << "\n";
        std::cout << "  Is Leaf: " << (is_leaf() ? "Yes" : "No") << "\n";
        std::cout << "  Is Root: " << (is_root() ? "Yes" : "No") << "\n";
        std::cout << "  Number of Keys: " << num_keys() << "\n";

        if (is_leaf())
        {
            std::cout << "  Next Leaf Block ID: " << next_leaf() << "\n";
            std::cout << "  Keys and Record IDs:\n";
            for (size_t i = 0; i < num_keys(); ++i)
            {
                std::cout << "    Key: " << leaf_keys()[i] << ", RID: (" 
                          << leaf_rids()[i].block_id << ", "
                          << leaf_rids()[i].slot_id << ")\n";
            }
        }
        else
        {
            std::cout << "  Internal Keys and Child Block IDs:\n";
            for (size_t i = 0; i < num_keys(); ++i)
            {
                std::cout << "    Key: " << internal_keys()[i] 
                          << ", Child Block ID: " << internal_children()[i] << "\n";
            }
            // Print the last child pointer
            std::cout << "    Last Child Block ID: " 
                      << internal_children()[num_keys()] << "\n";
        }
    }
};

#endif // BPLUS_NODE_HPP

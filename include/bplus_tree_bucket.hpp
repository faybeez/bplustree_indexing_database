#ifndef BPLUS_TREE_BUCKET_HPP
#define BPLUS_TREE_BUCKET_HPP

#include "config.hpp"
#include "disk_manager.hpp"
#include <memory>
#include <vector>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <cassert>

#pragma pack(push, 1)

// Overflow Block on disk for storing lists of RecordIDs for duplicate keys
template <size_t BLOCK_SIZE>
struct OverflowBlock {
    static constexpr size_t HEADER_SIZE = sizeof(block_id_t) + sizeof(uint16_t) + sizeof(uint16_t);
    static constexpr size_t MAX_RIDS = (BLOCK_SIZE >= HEADER_SIZE + sizeof(RecordID)) 
                                     ? ((BLOCK_SIZE - HEADER_SIZE) / sizeof(RecordID)) 
                                     : 1;

    block_id_t next_bucket{INVALID_BLOCK_ID};
    uint16_t   num_rids{0};
    uint16_t   pad{0};
    RecordID   rids[MAX_RIDS];
    uint8_t    padding[BLOCK_SIZE - HEADER_SIZE - (MAX_RIDS * sizeof(RecordID)) > 0 
                       ? BLOCK_SIZE - HEADER_SIZE - (MAX_RIDS * sizeof(RecordID)) 
                       : 1];

    OverflowBlock() {
        std::memset(this, 0, BLOCK_SIZE);
        next_bucket = INVALID_BLOCK_ID;
    }
};

// Node for Approach B (Deduplicated unique keys)
template <size_t BLOCK_SIZE>
struct BucketNode {
    static constexpr size_t HEADER_SIZE = 16;
    // Internal node: 16 + 4n + 4(n+1) <= BLOCK_SIZE => 8n + 20 <= BLOCK_SIZE
    static constexpr size_t INTERNAL_N = (BLOCK_SIZE >= 28) ? ((BLOCK_SIZE - 20) / 8) : 1;
    // Leaf node: 16 + 8(siblings) + 4n(keys) + 4n(bucket_ptr) <= BLOCK_SIZE => 8n + 24 <= BLOCK_SIZE
    static constexpr size_t LEAF_N = (BLOCK_SIZE >= 32) ? ((BLOCK_SIZE - 24) / 8) : 1;

    alignas(4) uint8_t data[BLOCK_SIZE];

    BucketNode() {
        std::memset(data, 0, BLOCK_SIZE);
    }

    uint8_t& is_leaf() { return data[0]; }
    const uint8_t& is_leaf() const { return data[0]; }

    uint16_t& num_keys() { return *reinterpret_cast<uint16_t*>(data + 2); }
    const uint16_t& num_keys() const { return *reinterpret_cast<const uint16_t*>(data + 2); }

    block_id_t& block_id() { return *reinterpret_cast<block_id_t*>(data + 4); }
    const block_id_t& block_id() const { return *reinterpret_cast<const block_id_t*>(data + 4); }

    block_id_t& parent_id() { return *reinterpret_cast<block_id_t*>(data + 8); }
    const block_id_t& parent_id() const { return *reinterpret_cast<const block_id_t*>(data + 8); }

    // Internal node accessors
    key_t* internal_keys() { return reinterpret_cast<key_t*>(data + HEADER_SIZE); }
    const key_t* internal_keys() const { return reinterpret_cast<const key_t*>(data + HEADER_SIZE); }

    block_id_t* internal_children() { return reinterpret_cast<block_id_t*>(data + HEADER_SIZE + (INTERNAL_N * sizeof(key_t))); }
    const block_id_t* internal_children() const { return reinterpret_cast<const block_id_t*>(data + HEADER_SIZE + (INTERNAL_N * sizeof(key_t))); }

    // Leaf node accessors
    block_id_t& next_leaf() { return *reinterpret_cast<block_id_t*>(data + HEADER_SIZE); }
    const block_id_t& next_leaf() const { return *reinterpret_cast<const block_id_t*>(data + HEADER_SIZE); }

    block_id_t& prev_leaf() { return *reinterpret_cast<block_id_t*>(data + HEADER_SIZE + sizeof(block_id_t)); }
    const block_id_t& prev_leaf() const { return *reinterpret_cast<const block_id_t*>(data + HEADER_SIZE + sizeof(block_id_t)); }

    key_t* leaf_keys() { return reinterpret_cast<key_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t)); }
    const key_t* leaf_keys() const { return reinterpret_cast<const key_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t)); }

    block_id_t* leaf_bucket_ids() { return reinterpret_cast<block_id_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t) + (LEAF_N * sizeof(key_t))); }
    const block_id_t* leaf_bucket_ids() const { return reinterpret_cast<const block_id_t*>(data + HEADER_SIZE + 2 * sizeof(block_id_t) + (LEAF_N * sizeof(key_t))); }
};

#pragma pack(pop)

// Approach B: Inverted Bucket B+ Tree (Only unique keys stored in tree, duplicates chained in bucket blocks)
template <size_t BLOCK_SIZE>
class BPlusTreeBucket {
public:
    using NodeType = BucketNode<BLOCK_SIZE>;
    using BucketType = OverflowBlock<BLOCK_SIZE>;

    static constexpr size_t INTERNAL_N = NodeType::INTERNAL_N;
    static constexpr size_t LEAF_N = NodeType::LEAF_N;

    explicit BPlusTreeBucket(const std::string& index_filepath, const std::string& bucket_filepath)
        : index_disk_(std::make_unique<DiskManager>(index_filepath, BLOCK_SIZE)),
          bucket_disk_(std::make_unique<DiskManager>(bucket_filepath, BLOCK_SIZE)) {

        if (index_disk_->get_total_blocks() == 0) {
            root_id_ = index_disk_->allocate_block();
            NodeType root;
            root.is_leaf() = 1;
            root.num_keys() = 0;
            root.block_id() = root_id_;
            root.parent_id() = INVALID_BLOCK_ID;
            root.next_leaf() = INVALID_BLOCK_ID;
            root.prev_leaf() = INVALID_BLOCK_ID;
            index_disk_->write_block(root_id_, root.data);
            tree_height_ = 1;
        } else {
            root_id_ = 0;
            compute_tree_metrics();
        }
    }

    ~BPlusTreeBucket() = default;

    size_t get_internal_n() const { return INTERNAL_N; }
    size_t get_leaf_n() const { return LEAF_N; }
    size_t get_total_index_nodes() const { return index_disk_->get_total_blocks(); }
    size_t get_total_bucket_blocks() const { return bucket_disk_->get_total_blocks(); }
    size_t get_tree_height() const { return tree_height_; }

    void insert(key_t key, const RecordID& rid) {
        block_id_t leaf_id = find_leaf_node(root_id_, key);
        NodeType leaf;
        index_disk_->read_block(leaf_id, leaf.data);

        // Check if key already exists in leaf
        for (uint16_t i = 0; i < leaf.num_keys(); ++i) {
            if (std::abs(leaf.leaf_keys()[i] - key) < 1e-6) {
                // Key exists: append RID to existing bucket chain
                append_to_bucket(leaf.leaf_bucket_ids()[i], rid);
                return;
            }
        }

        // Key is new: create a new bucket block for it
        block_id_t bucket_id = bucket_disk_->allocate_block();
        BucketType bkt;
        bkt.rids[0] = rid;
        bkt.num_rids = 1;
        bucket_disk_->write_block(bucket_id, &bkt);

        if (leaf.num_keys() < LEAF_N) {
            insert_into_leaf_sorted(leaf, key, bucket_id);
            index_disk_->write_block(leaf_id, leaf.data);
        } else {
            split_and_insert_leaf(leaf, key, bucket_id);
        }
    }

    std::vector<RecordID> search_strictly_greater(key_t threshold, size_t& out_index_nodes_accessed, size_t& out_bucket_blocks_accessed) {
        std::vector<RecordID> results;
        index_disk_->reset_io_counters();
        bucket_disk_->reset_io_counters();

        block_id_t curr_id = root_id_;
        NodeType node;

        while (true) {
            index_disk_->read_block(curr_id, node.data);
            if (node.is_leaf()) break;

            uint16_t idx = 0;
            while (idx < node.num_keys() && threshold >= node.internal_keys()[idx]) {
                idx++;
            }
            curr_id = node.internal_children()[idx];
        }

        while (curr_id != INVALID_BLOCK_ID) {
            index_disk_->read_block(curr_id, node.data);
            for (uint16_t i = 0; i < node.num_keys(); ++i) {
                if (node.leaf_keys()[i] > threshold) {
                    // Traverse bucket chain
                    block_id_t bkt_id = node.leaf_bucket_ids()[i];
                    while (bkt_id != INVALID_BLOCK_ID) {
                        BucketType bkt;
                        bucket_disk_->read_block(bkt_id, &bkt);
                        for (uint16_t j = 0; j < bkt.num_rids; ++j) {
                            results.push_back(bkt.rids[j]);
                        }
                        bkt_id = bkt.next_bucket;
                    }
                }
            }
            curr_id = node.next_leaf();
        }

        out_index_nodes_accessed = index_disk_->get_unique_blocks_accessed();
        out_bucket_blocks_accessed = bucket_disk_->get_unique_blocks_accessed();
        return results;
    }

    void report_statistics() const {
        std::cout << "\n=======================================================\n";
        std::cout << "   APPROACH B: DEDUPLICATED INVERTED BUCKET B+ TREE    \n";
        std::cout << "=======================================================\n";
        std::cout << "• Parameter n (Internal Nodes): " << INTERNAL_N << " keys\n";
        std::cout << "• Parameter n (Leaf Nodes):     " << LEAF_N << " unique keys\n";
        std::cout << "• Total B+ Tree Nodes:          " << index_disk_->get_total_blocks() << " blocks\n";
        std::cout << "• Total Chained Bucket Blocks:  " << bucket_disk_->get_total_blocks() << " blocks\n";
        std::cout << "• Tree Height (Levels):         " << tree_height_ << " levels\n";
        std::cout << "• Root Keys:                    ";
        print_root_keys();
        std::cout << "\n=======================================================\n\n";
    }

    void print_root_keys() const {
        NodeType root;
        index_disk_->read_block(root_id_, root.data);
        std::cout << "[";
        const key_t* keys = root.is_leaf() ? root.leaf_keys() : root.internal_keys();
        for (uint16_t i = 0; i < root.num_keys(); ++i) {
            std::cout << std::fixed << std::setprecision(3) << keys[i];
            if (i + 1 < root.num_keys()) std::cout << ", ";
        }
        std::cout << "] (" << root.num_keys() << " keys)";
    }

private:
    std::unique_ptr<DiskManager> index_disk_;
    std::unique_ptr<DiskManager> bucket_disk_;
    block_id_t root_id_{0};
    size_t tree_height_{1};

    block_id_t find_leaf_node(block_id_t curr_id, key_t key) {
        NodeType node;
        index_disk_->read_block(curr_id, node.data);
        if (node.is_leaf()) return curr_id;

        uint16_t i = 0;
        while (i < node.num_keys() && key >= node.internal_keys()[i]) i++;
        return find_leaf_node(node.internal_children()[i], key);
    }

    void append_to_bucket(block_id_t head_id, const RecordID& rid) {
        block_id_t curr = head_id;
        BucketType bkt;

        while (true) {
            bucket_disk_->read_block(curr, &bkt);
            if (bkt.num_rids < BucketType::MAX_RIDS) {
                bkt.rids[bkt.num_rids++] = rid;
                bucket_disk_->write_block(curr, &bkt);
                return;
            }
            if (bkt.next_bucket == INVALID_BLOCK_ID) {
                // Allocate next bucket block
                block_id_t new_bkt = bucket_disk_->allocate_block();
                bkt.next_bucket = new_bkt;
                bucket_disk_->write_block(curr, &bkt);

                BucketType fresh;
                fresh.rids[0] = rid;
                fresh.num_rids = 1;
                bucket_disk_->write_block(new_bkt, &fresh);
                return;
            }
            curr = bkt.next_bucket;
        }
    }

    void insert_into_leaf_sorted(NodeType& leaf, key_t key, block_id_t bucket_id) {
        int i = leaf.num_keys() - 1;
        key_t* keys = leaf.leaf_keys();
        block_id_t* bkts = leaf.leaf_bucket_ids();

        while (i >= 0 && keys[i] > key) {
            keys[i + 1] = keys[i];
            bkts[i + 1] = bkts[i];
            i--;
        }
        keys[i + 1] = key;
        bkts[i + 1] = bucket_id;
        leaf.num_keys()++;
    }

    void split_and_insert_leaf(NodeType& leaf, key_t key, block_id_t bucket_id) {
        std::vector<key_t> temp_keys(LEAF_N + 1);
        std::vector<block_id_t> temp_bkts(LEAF_N + 1);

        uint16_t n = leaf.num_keys();
        uint16_t insert_pos = 0;
        while (insert_pos < n && leaf.leaf_keys()[insert_pos] <= key) insert_pos++;

        for (uint16_t i = 0, j = 0; i <= n; ++i) {
            if (i == insert_pos) {
                temp_keys[i] = key;
                temp_bkts[i] = bucket_id;
            } else {
                temp_keys[i] = leaf.leaf_keys()[j];
                temp_bkts[i] = leaf.leaf_bucket_ids()[j++];
            }
        }

        NodeType right_leaf;
        block_id_t right_id = index_disk_->allocate_block();
        right_leaf.is_leaf() = 1;
        right_leaf.block_id() = right_id;
        right_leaf.parent_id() = leaf.parent_id();

        size_t split = (LEAF_N + 1) / 2;
        leaf.num_keys() = static_cast<uint16_t>(split);
        for (size_t i = 0; i < split; ++i) {
            leaf.leaf_keys()[i] = temp_keys[i];
            leaf.leaf_bucket_ids()[i] = temp_bkts[i];
        }

        size_t right_count = (LEAF_N + 1) - split;
        right_leaf.num_keys() = static_cast<uint16_t>(right_count);
        for (size_t i = 0; i < right_count; ++i) {
            right_leaf.leaf_keys()[i] = temp_keys[split + i];
            right_leaf.leaf_bucket_ids()[i] = temp_bkts[split + i];
        }

        right_leaf.next_leaf() = leaf.next_leaf();
        right_leaf.prev_leaf() = leaf.block_id();
        leaf.next_leaf() = right_id;

        index_disk_->write_block(leaf.block_id(), leaf.data);
        index_disk_->write_block(right_id, right_leaf.data);

        insert_into_parent(leaf.block_id(), right_leaf.leaf_keys()[0], right_id);
    }

    void insert_into_parent(block_id_t left_id, key_t key, block_id_t right_id) {
        NodeType left;
        index_disk_->read_block(left_id, left.data);

        if (left_id == root_id_) {
            NodeType new_root;
            block_id_t new_root_id = index_disk_->allocate_block();
            new_root.is_leaf() = 0;
            new_root.block_id() = new_root_id;
            new_root.parent_id() = INVALID_BLOCK_ID;
            new_root.num_keys() = 1;

            new_root.internal_keys()[0] = key;
            new_root.internal_children()[0] = left_id;
            new_root.internal_children()[1] = right_id;

            left.parent_id() = new_root_id;
            NodeType right;
            index_disk_->read_block(right_id, right.data);
            right.parent_id() = new_root_id;

            index_disk_->write_block(left_id, left.data);
            index_disk_->write_block(right_id, right.data);
            index_disk_->write_block(new_root_id, new_root.data);

            root_id_ = new_root_id;
            tree_height_++;
            return;
        }

        block_id_t parent_id = left.parent_id();
        NodeType parent;
        index_disk_->read_block(parent_id, parent.data);

        if (parent.num_keys() < INTERNAL_N) {
            int i = parent.num_keys() - 1;
            while (i >= 0 && parent.internal_keys()[i] > key) {
                parent.internal_keys()[i + 1] = parent.internal_keys()[i];
                parent.internal_children()[i + 2] = parent.internal_children()[i + 1];
                i--;
            }
            parent.internal_keys()[i + 1] = key;
            parent.internal_children()[i + 2] = right_id;
            parent.num_keys()++;
            index_disk_->write_block(parent_id, parent.data);
        } else {
            // Internal split
            std::vector<key_t> temp_k(INTERNAL_N + 1);
            std::vector<block_id_t> temp_c(INTERNAL_N + 2);

            uint16_t insert_pos = 0;
            while (insert_pos < parent.num_keys() && parent.internal_keys()[insert_pos] <= key) insert_pos++;

            for (uint16_t i = 0, j = 0; i <= parent.num_keys(); ++i) {
                if (i == insert_pos) temp_k[i] = key;
                else temp_k[i] = parent.internal_keys()[j++];
            }
            for (uint16_t i = 0, j = 0; i <= parent.num_keys() + 1; ++i) {
                if (i == insert_pos + 1) temp_c[i] = right_id;
                else temp_c[i] = parent.internal_children()[j++];
            }

            NodeType right_int;
            block_id_t right_int_id = index_disk_->allocate_block();
            right_int.is_leaf() = 0;
            right_int.block_id() = right_int_id;
            right_int.parent_id() = parent.parent_id();

            size_t median = (INTERNAL_N + 1) / 2;
            key_t push = temp_k[median];

            parent.num_keys() = static_cast<uint16_t>(median);
            for (size_t i = 0; i < median; ++i) {
                parent.internal_keys()[i] = temp_k[i];
                parent.internal_children()[i] = temp_c[i];
            }
            parent.internal_children()[median] = temp_c[median];

            size_t r_count = (INTERNAL_N + 1) - (median + 1);
            right_int.num_keys() = static_cast<uint16_t>(r_count);
            for (size_t i = 0; i < r_count; ++i) {
                right_int.internal_keys()[i] = temp_k[median + 1 + i];
                right_int.internal_children()[i] = temp_c[median + 1 + i];
            }
            right_int.internal_children()[r_count] = temp_c[INTERNAL_N + 1];

            for (size_t i = 0; i <= r_count; ++i) {
                NodeType child;
                index_disk_->read_block(right_int.internal_children()[i], child.data);
                child.parent_id() = right_int_id;
                index_disk_->write_block(right_int.internal_children()[i], child.data);
            }

            index_disk_->write_block(parent.block_id(), parent.data);
            index_disk_->write_block(right_int_id, right_int.data);
            insert_into_parent(parent.block_id(), push, right_int_id);
        }
    }

    void compute_tree_metrics() {
        tree_height_ = 0;
        block_id_t curr = root_id_;
        NodeType node;
        while (curr != INVALID_BLOCK_ID) {
            tree_height_++;
            index_disk_->read_block(curr, node.data);
            if (node.is_leaf()) break;
            curr = node.internal_children()[0];
        }
    }
};

#endif // BPLUS_TREE_BUCKET_HPP

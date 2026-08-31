#ifndef BPLUS_TREE_HPP
#define BPLUS_TREE_HPP

#include "config.hpp"
#include "bplus_node.hpp"
#include "disk_manager.hpp"
#include <memory>
#include <vector>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <cassert>

template <size_t BLOCK_SIZE>
class BPlusTree {
public:
    using NodeType = BPlusNode<BLOCK_SIZE>;
    static constexpr size_t INTERNAL_N = NodeType::INTERNAL_N;
    static constexpr size_t LEAF_N = NodeType::LEAF_N;

    explicit BPlusTree(const std::string& index_filepath)
        : disk_manager_(std::make_unique<DiskManager>(index_filepath, BLOCK_SIZE)) {
        
        if (disk_manager_->get_total_blocks() == 0) {
            // New tree: initialize an empty leaf root node
            root_block_id_ = disk_manager_->allocate_block();
            NodeType root_node;
            root_node.set_leaf(true);
            root_node.set_num_keys(0);
            root_node.set_block_id(root_block_id_);
            root_node.set_parent_id(INVALID_BLOCK_ID);
            root_node.next_leaf() = INVALID_BLOCK_ID;
            root_node.prev_leaf() = INVALID_BLOCK_ID;

            disk_manager_->write_block(root_block_id_, root_node.data);
            tree_height_ = 1;
            total_nodes_ = 1;
        } else {
            // Existing tree: root is assumed at block 0 initially
            root_block_id_ = 0;
            NodeType root_node;
            disk_manager_->read_block(root_block_id_, root_node.data);
            // Height calculation can be done via traversal
            compute_tree_metrics();
        }
    }

    ~BPlusTree() = default;

    // Parameter n accessor
    size_t get_internal_n() const { return INTERNAL_N; }
    size_t get_leaf_n() const { return LEAF_N; }
    size_t get_total_nodes() const { return total_nodes_; }
    size_t get_tree_height() const { return tree_height_; }
    block_id_t get_root_id() const { return root_block_id_; }

    DiskManager* get_disk_manager() { return disk_manager_.get(); }

    // Task 2 Required: Insert key and RecordID
    void insert(key_t key, const RecordID& rid) {
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data);

        // Find appropriate leaf node
        block_id_t leaf_id = find_leaf_node(root_block_id_, key);
        NodeType leaf;
        disk_manager_->read_block(leaf_id, leaf.data);

        if (leaf.num_keys() < LEAF_N) {
            insert_into_leaf_sorted(leaf, key, rid);
            disk_manager_->write_block(leaf_id, leaf.data);
        } else {
            split_and_insert_leaf(leaf, key, rid);
        }
    }

    // Task 3: Range query for FG_PCT_home strictly above threshold
    std::vector<RecordID> search_strictly_greater(key_t threshold, size_t& out_index_nodes_accessed) {
        std::vector<RecordID> results;
        disk_manager_->reset_io_counters();

        // 1. Traverse to the first leaf node that could contain a key > threshold
        block_id_t curr_id = root_block_id_;
        NodeType node;

        while (true) {
            disk_manager_->read_block(curr_id, node.data);
            if (node.is_leaf()) break;

            // Internal node binary / linear search
            uint16_t num_keys = node.num_keys();
            const key_t* keys = node.internal_keys();
            const block_id_t* children = node.internal_children();

            uint16_t idx = 0;
            while (idx < num_keys && threshold >= keys[idx]) {
                idx++;
            }
            curr_id = children[idx];
        }

        // 2. Scan through leaf nodes using sibling pointers
        while (curr_id != INVALID_BLOCK_ID) {
            disk_manager_->read_block(curr_id, node.data);
            uint16_t num_keys = node.num_keys();
            const key_t* keys = node.leaf_keys();
            const RecordID* rids = node.leaf_rids();

            for (uint16_t i = 0; i < num_keys; ++i) {
                if (keys[i] > threshold) {
                    results.push_back(rids[i]);
                }
            }
            curr_id = node.next_leaf();
        }

        out_index_nodes_accessed = disk_manager_->get_unique_blocks_accessed();
        return results;
    }

    // Task 3: Delete all keys strictly above threshold
    size_t delete_strictly_greater(key_t threshold) {
        // Collect all leaf nodes that have keys > threshold
        block_id_t curr_id = root_block_id_;
        NodeType node;

        while (true) {
            disk_manager_->read_block(curr_id, node.data);
            if (node.is_leaf()) break;

            const key_t* keys = node.internal_keys();
            const block_id_t* children = node.internal_children();
            uint16_t idx = 0;
            while (idx < node.num_keys() && threshold >= keys[idx]) {
                idx++;
            }
            curr_id = children[idx];
        }

        size_t deleted_count = 0;
        // Scan leaves and filter in-place
        while (curr_id != INVALID_BLOCK_ID) {
            disk_manager_->read_block(curr_id, node.data);
            uint16_t old_keys = node.num_keys();
            key_t* keys = node.leaf_keys();
            RecordID* rids = node.leaf_rids();

            uint16_t write_idx = 0;
            for (uint16_t i = 0; i < old_keys; ++i) {
                if (keys[i] <= threshold) {
                    keys[write_idx] = keys[i];
                    rids[write_idx] = rids[i];
                    write_idx++;
                } else {
                    deleted_count++;
                }
            }

            node.set_num_keys(write_idx);
            disk_manager_->write_block(curr_id, node.data);

            curr_id = node.next_leaf();
        }

        // Recompute tree metrics and remove any empty nodes/levels if applicable
        rebalance_tree_after_range_deletion();
        return deleted_count;
    }

    // Task 2 & Task 3 Required Statistics Reporting
    void report_task_2_statistics() const {
        std::cout << "\n========================================\n";
        std::cout << "         TASK 2: B+ TREE INDEX          \n";
        std::cout << "========================================\n";
        std::cout << "• Parameter n (Internal Nodes): " << INTERNAL_N << " keys (max " << INTERNAL_N + 1 << " pointers)\n";
        std::cout << "• Parameter n (Leaf Nodes):     " << LEAF_N << " records/keys\n";
        std::cout << "• Total Number of Nodes:        " << total_nodes_ << "\n";
        std::cout << "• Number of Levels (Height):    " << tree_height_ << "\n";
        std::cout << "• Content of Root Node (Keys):  ";
        print_root_keys();
        std::cout << "\n========================================\n\n";
    }

    void print_root_keys() const {
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data);
        uint16_t num_keys = root.num_keys();

        std::cout << "[";
        if (root.is_leaf()) {
            const key_t* keys = root.leaf_keys();
            for (uint16_t i = 0; i < num_keys; ++i) {
                std::cout << std::fixed << std::setprecision(3) << keys[i];
                if (i + 1 < num_keys) std::cout << ", ";
            }
        } else {
            const key_t* keys = root.internal_keys();
            for (uint16_t i = 0; i < num_keys; ++i) {
                std::cout << std::fixed << std::setprecision(3) << keys[i];
                if (i + 1 < num_keys) std::cout << ", ";
            }
        }
        std::cout << "] (" << num_keys << " keys)";
    }

private:
    std::unique_ptr<DiskManager> disk_manager_;
    block_id_t root_block_id_{0};
    size_t tree_height_{1};
    size_t total_nodes_{1};

    block_id_t find_leaf_node(block_id_t curr_id, key_t key) {
        NodeType node;
        disk_manager_->read_block(curr_id, node.data);

        if (node.is_leaf()) {
            return curr_id;
        }

        uint16_t num_keys = node.num_keys();
        const key_t* keys = node.internal_keys();
        const block_id_t* children = node.internal_children();

        uint16_t i = 0;
        while (i < num_keys && key >= keys[i]) {
            i++;
        }
        return find_leaf_node(children[i], key);
    }

    void insert_into_leaf_sorted(NodeType& leaf, key_t key, const RecordID& rid) {
        uint16_t n = leaf.num_keys();
        key_t* keys = leaf.leaf_keys();
        RecordID* rids = leaf.leaf_rids();

        int i = n - 1;
        while (i >= 0 && keys[i] > key) {
            keys[i + 1] = keys[i];
            rids[i + 1] = rids[i];
            i--;
        }
        keys[i + 1] = key;
        rids[i + 1] = rid;
        leaf.set_num_keys(n + 1);
    }

    void split_and_insert_leaf(NodeType& leaf, key_t key, const RecordID& rid) {
        // Collect all LEAF_N + 1 elements into temporary buffers
        std::vector<key_t> temp_keys(LEAF_N + 1);
        std::vector<RecordID> temp_rids(LEAF_N + 1);

        uint16_t n = leaf.num_keys();
        const key_t* l_keys = leaf.leaf_keys();
        const RecordID* l_rids = leaf.leaf_rids();

        uint16_t insert_pos = 0;
        while (insert_pos < n && l_keys[insert_pos] <= key) {
            insert_pos++;
        }

        for (uint16_t i = 0, j = 0; i <= n; ++i) {
            if (i == insert_pos) {
                temp_keys[i] = key;
                temp_rids[i] = rid;
            } else {
                temp_keys[i] = l_keys[j];
                temp_rids[i] = l_rids[j];
                j++;
            }
        }

        // Allocate right leaf node
        NodeType right_leaf;
        block_id_t right_id = disk_manager_->allocate_block();
        total_nodes_++;

        right_leaf.set_leaf(true);
        right_leaf.set_block_id(right_id);
        right_leaf.set_parent_id(leaf.parent_id());

        // Split point
        size_t split = (LEAF_N + 1) / 2;

        // Left leaf keeps [0 .. split-1]
        leaf.set_num_keys(static_cast<uint16_t>(split));
        for (size_t i = 0; i < split; ++i) {
            leaf.leaf_keys()[i] = temp_keys[i];
            leaf.leaf_rids()[i] = temp_rids[i];
        }

        // Right leaf gets [split .. LEAF_N]
        size_t right_count = (LEAF_N + 1) - split;
        right_leaf.set_num_keys(static_cast<uint16_t>(right_count));
        for (size_t i = 0; i < right_count; ++i) {
            right_leaf.leaf_keys()[i] = temp_keys[split + i];
            right_leaf.leaf_rids()[i] = temp_rids[split + i];
        }

        // Update sibling chain
        right_leaf.next_leaf() = leaf.next_leaf();
        right_leaf.prev_leaf() = leaf.block_id();
        leaf.next_leaf() = right_id;

        if (right_leaf.next_leaf() != INVALID_BLOCK_ID) {
            NodeType next_node;
            disk_manager_->read_block(right_leaf.next_leaf(), next_node.data);
            next_node.prev_leaf() = right_id;
            disk_manager_->write_block(right_leaf.next_leaf(), next_node.data);
        }

        // Write both leaves to disk
        disk_manager_->write_block(leaf.block_id(), leaf.data);
        disk_manager_->write_block(right_id, right_leaf.data);

        // Copy up the first key of the right leaf to the parent
        key_t push_key = right_leaf.leaf_keys()[0];
        insert_into_parent(leaf.block_id(), push_key, right_id);
    }

    void insert_into_parent(block_id_t left_id, key_t key, block_id_t right_id) {
        NodeType left;
        disk_manager_->read_block(left_id, left.data);

        if (left_id == root_block_id_) {
            // Root was split, create a new root
            NodeType new_root;
            block_id_t new_root_id = disk_manager_->allocate_block();
            total_nodes_++;

            new_root.set_leaf(false);
            new_root.set_block_id(new_root_id);
            new_root.set_parent_id(INVALID_BLOCK_ID);
            new_root.set_num_keys(1);

            new_root.internal_keys()[0] = key;
            new_root.internal_children()[0] = left_id;
            new_root.internal_children()[1] = right_id;

            left.set_parent_id(new_root_id);
            NodeType right;
            disk_manager_->read_block(right_id, right.data);
            right.set_parent_id(new_root_id);

            disk_manager_->write_block(left_id, left.data);
            disk_manager_->write_block(right_id, right.data);
            disk_manager_->write_block(new_root_id, new_root.data);

            root_block_id_ = new_root_id;
            tree_height_++;
            return;
        }

        block_id_t parent_id = left.parent_id();
        NodeType parent;
        disk_manager_->read_block(parent_id, parent.data);

        if (parent.num_keys() < INTERNAL_N) {
            insert_into_internal_sorted(parent, key, right_id);
            disk_manager_->write_block(parent_id, parent.data);
        } else {
            split_and_insert_internal(parent, key, right_id);
        }
    }

    void insert_into_internal_sorted(NodeType& node, key_t key, block_id_t right_child) {
        uint16_t n = node.num_keys();
        key_t* keys = node.internal_keys();
        block_id_t* children = node.internal_children();

        int i = n - 1;
        while (i >= 0 && keys[i] > key) {
            keys[i + 1] = keys[i];
            children[i + 2] = children[i + 1];
            i--;
        }
        keys[i + 1] = key;
        children[i + 2] = right_child;
        node.set_num_keys(n + 1);
    }

    void split_and_insert_internal(NodeType& parent, key_t key, block_id_t right_child) {
        std::vector<key_t> temp_keys(INTERNAL_N + 1);
        std::vector<block_id_t> temp_children(INTERNAL_N + 2);

        uint16_t n = parent.num_keys();
        const key_t* p_keys = parent.internal_keys();
        const block_id_t* p_children = parent.internal_children();

        uint16_t insert_pos = 0;
        while (insert_pos < n && p_keys[insert_pos] <= key) {
            insert_pos++;
        }

        // Copy keys
        for (uint16_t i = 0, j = 0; i <= n; ++i) {
            if (i == insert_pos) {
                temp_keys[i] = key;
            } else {
                temp_keys[i] = p_keys[j++];
            }
        }

        // Copy children
        for (uint16_t i = 0, j = 0; i <= n + 1; ++i) {
            if (i == insert_pos + 1) {
                temp_children[i] = right_child;
            } else {
                temp_children[i] = p_children[j++];
            }
        }

        NodeType right_internal;
        block_id_t right_id = disk_manager_->allocate_block();
        total_nodes_++;

        right_internal.set_leaf(false);
        right_internal.set_block_id(right_id);
        right_internal.set_parent_id(parent.parent_id());

        // Median index to push up
        size_t median_idx = (INTERNAL_N + 1) / 2;
        key_t push_key = temp_keys[median_idx];

        // Left internal keeps [0 .. median_idx - 1]
        parent.set_num_keys(static_cast<uint16_t>(median_idx));
        for (size_t i = 0; i < median_idx; ++i) {
            parent.internal_keys()[i] = temp_keys[i];
            parent.internal_children()[i] = temp_children[i];
        }
        parent.internal_children()[median_idx] = temp_children[median_idx];

        // Right internal gets [median_idx + 1 .. INTERNAL_N]
        size_t right_key_count = (INTERNAL_N + 1) - (median_idx + 1);
        right_internal.set_num_keys(static_cast<uint16_t>(right_key_count));
        for (size_t i = 0; i < right_key_count; ++i) {
            right_internal.internal_keys()[i] = temp_keys[median_idx + 1 + i];
            right_internal.internal_children()[i] = temp_children[median_idx + 1 + i];
        }
        right_internal.internal_children()[right_key_count] = temp_children[INTERNAL_N + 1];

        // Update parent IDs of all children moved to the right internal node
        for (size_t i = 0; i <= right_key_count; ++i) {
            block_id_t child_id = right_internal.internal_children()[i];
            NodeType child;
            disk_manager_->read_block(child_id, child.data);
            child.set_parent_id(right_id);
            disk_manager_->write_block(child_id, child.data);
        }

        disk_manager_->write_block(parent.block_id(), parent.data);
        disk_manager_->write_block(right_id, right_internal.data);

        // Recursively insert median key into grandparent
        insert_into_parent(parent.block_id(), push_key, right_id);
    }

    void compute_tree_metrics() {
        // Compute height by traversing down from root
        tree_height_ = 0;
        block_id_t curr = root_block_id_;
        NodeType node;
        while (curr != INVALID_BLOCK_ID) {
            tree_height_++;
            disk_manager_->read_block(curr, node.data);
            if (node.is_leaf()) break;
            curr = node.internal_children()[0];
        }
        total_nodes_ = disk_manager_->get_total_blocks();
    }

    void rebalance_tree_after_range_deletion() {
        // If root becomes an internal node with 0 keys (e.g. collapsed), child becomes new root
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data);
        if (!root.is_leaf() && root.num_keys() == 0) {
            root_block_id_ = root.internal_children()[0];
            NodeType new_root;
            disk_manager_->read_block(root_block_id_, new_root.data);
            new_root.set_parent_id(INVALID_BLOCK_ID);
            disk_manager_->write_block(root_block_id_, new_root.data);
            tree_height_--;
        }
        compute_tree_metrics();
    }
};

#endif // BPLUS_TREE_HPP

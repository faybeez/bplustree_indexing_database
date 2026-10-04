#ifndef BPLUS_TREE_HPP
#define BPLUS_TREE_HPP

#include "config.hpp"
#include "bplus_node.hpp"
#include "bplus_overflow_node.hpp"
#include "disk_manager.hpp"
#include <memory>
#include <vector>
#include <iostream>
#include <iomanip>
#include <algorithm>
#include <cassert>

template <size_t BLOCK_SIZE>
class BPlusTree
{
public:
    using NodeType = BPlusNode<BLOCK_SIZE>;
    using OverflowNodeType = OverflowNode<BLOCK_SIZE>;
    static constexpr size_t INTERNAL_N = NodeType::INTERNAL_N;
    static constexpr size_t LEAF_N = NodeType::LEAF_N;

    // constructor
    explicit BPlusTree(const std::string &index_filepath)
        : disk_manager_(std::make_unique<DiskManager>(index_filepath, BLOCK_SIZE)) // depends on disk manager
    {

        std::string free_list_filepath = index_filepath + ".freelist";

    if (!disk_manager_->configure_free_list(free_list_filepath))
    {
        throw std::runtime_error("Failed to load B+ tree free list");
    }


        if (disk_manager_->get_total_blocks() == 0) // if no tree: initialization starts
        {
            root_block_id_ = disk_manager_->allocate_block();
            NodeType root_node;
            root_node.set_leaf(true);
            root_node.set_root(true);
            root_node.set_num_keys(0);
            root_node.set_block_id(root_block_id_);
            root_node.set_parent_id(INVALID_BLOCK_ID);
            root_node.next_leaf() = INVALID_BLOCK_ID;

            disk_manager_->write_block(root_block_id_, root_node.data);
            tree_height_ = 1;
            total_nodes_ = 1;
        }
        else // existing tree, finds root block
        {
            // check all blocks to find root block
            root_block_id_ = find_root_block();

            if (root_block_id_ == INVALID_BLOCK_ID)
            {
                throw std::runtime_error("B+ tree root node not found");
            }
            NodeType root_node;
            disk_manager_->read_block(root_block_id_, root_node.data);
            // height calculation via traversal
            compute_tree_metrics();
        }
    }

    ~BPlusTree() = default;

    // access to params
    size_t get_internal_n() const { return INTERNAL_N; }
    size_t get_leaf_n() const { return LEAF_N; }
    size_t get_total_nodes() const { return total_nodes_; }
    size_t get_tree_height() const { return tree_height_; }
    block_id_t get_root_id() const { return root_block_id_; }

    DiskManager *get_disk_manager() { return disk_manager_.get(); }

    // insert key + record pointer
    void insert_key(key_t key, const RecordID &rid)
    {
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data); // read root block data

        // find appropriate leaf node
        block_id_t leaf_id = find_leaf_node(root_block_id_, key);
        NodeType leaf;
        disk_manager_->read_block(leaf_id, leaf.data);

        // insertion
        insert_into_leaf_sorted(leaf, key, rid);
    }

    // delete key + record pointer
    bool delete_key(key_t key, const RecordID &rid)
    {
        block_id_t leaf_id = find_leaf_node(root_block_id_, key);

        NodeType leaf;
        disk_manager_->read_block(leaf_id, leaf.data);

        key_t *keys = leaf.leaf_keys();
        RecordID *rids = leaf.leaf_rids();

        uint16_t n = leaf.num_keys();
        key_t old_first_key = keys[0];

        // find key
        uint16_t pos = 0;

        while (pos < n && keys[pos] < key)
            ++pos;

        if (pos == n || keys[pos] != key) // key doesn't exist
            return false;

        delete_overflow_blocks(rids[pos].block_id); // free the blocks in memory

        // remove key and pointer by shifting everything after to the left
        for (uint16_t i = pos; i + 1 < n; ++i)
        {
            keys[i] = keys[i + 1];
            rids[i] = rids[i + 1];
        }

        leaf.set_num_keys(n - 1);
        disk_manager_->write_block(leaf_id, leaf.data);

        // root leaf is allowed to have fewer than minimum
        if (leaf_id == root_block_id_)
            return true;

        // if has enough keys, no need to rebalance
        if (leaf.num_keys() >= min_leaf_keys())
        {
            if (keys[0] != old_first_key) // if the deleted key was the first key, update parent separator
            {
                update_parent_separator(keys[0], leaf_id, leaf.parent_id());
            }
            return true;
        }

        rebalance_after_delete(leaf_id);

        return true;
    }

    // rebalance tree after deletion
    void rebalance_after_delete(block_id_t node_id)
    {
        NodeType node;

        if (!disk_manager_->read_block(node_id, node.data))
        {
            throw std::runtime_error("Failed to read node");
        }

        // root case: if reach root
        if (node_id == root_block_id_)
        {
            handle_root_after_delete();
            return;
        }

        // check if node has enough keys
        size_t min_keys;

        if (node.is_leaf())
            min_keys = min_leaf_keys();
        else
            min_keys = min_internal_keys();

        // node has enough keys, no need to rebalance
        if (node.num_keys() >= min_keys)
            return;

        // find parent + index of node in parent
        block_id_t parent_id = node.parent_id();
        NodeType parent;

        if (!disk_manager_->read_block(parent_id, parent.data))
        {
            throw std::runtime_error("Failed to read parent");
        }

        int node_index = find_child_index(parent, node_id);

        if (node_index < 0)
        {
            throw std::runtime_error("Node not found in parent");
        }

        // try borrowing from the left
        if (node_index > 0)
        {
            block_id_t left_id = parent.internal_children()[node_index - 1];
            NodeType left;

            if (!disk_manager_->read_block(left_id, left.data))
            {
                throw std::runtime_error("Failed to read left sibling");
            }

            bool borrowed = false;

            if (node.is_leaf())
            {
                borrowed = borrow_from_sibling_leaf(node, left, parent, node_index, true);
            }
            else
            {
                borrowed = borrow_from_sibling_internal(node, left, parent, node_index, true);
            }

            if (borrowed) // if successful
            {
                disk_manager_->write_block(node_id, node.data);
                disk_manager_->write_block(left_id, left.data);
                disk_manager_->write_block(parent_id, parent.data);
                return;
            }
        }

        // try borrowing from the right
        if (node_index < parent.num_keys())
        {
            block_id_t right_id = parent.internal_children()[node_index + 1];
            NodeType right;

            if (!disk_manager_->read_block(right_id, right.data))
            {
                throw std::runtime_error("Failed to read right sibling");
            }

            bool borrowed = false;

            if (node.is_leaf())
            {
                borrowed = borrow_from_sibling_leaf(node, right, parent, node_index, false);
            }
            else
            {
                borrowed = borrow_from_sibling_internal(node, right, parent, node_index, false);
            }

            if (borrowed)
            {
                disk_manager_->write_block(node_id, node.data);
                disk_manager_->write_block(right_id, right.data);
                disk_manager_->write_block(parent_id, parent.data);
                return;
            }
        }

        // if cannot borrow, must merge
        if (node_index > 0) // has left sibling, merge with left
        {
            block_id_t left_id = parent.internal_children()[node_index - 1];
            NodeType left;

            if (!disk_manager_->read_block(left_id, left.data))
            {
                throw std::runtime_error("Failed to read left sibling");
            }

            uint16_t separator_index = static_cast<uint16_t>(node_index - 1);
            bool merged = false;

            if (node.is_leaf())
            {
                merged = merge_leaf_nodes(left, node, parent, separator_index);
            }
            else
            {
                merged = merge_internal_nodes(left, node, parent, separator_index);
            }

            if (!merged)
            {
                throw std::runtime_error("Failed to merge with left sibling");
            }

            if (!disk_manager_->write_block(left_id, left.data))
            {
                throw std::runtime_error("Failed to write merged node");
            }

            // parent lost a key, update
            if (!disk_manager_->write_block(parent_id, parent.data))
            {
                throw std::runtime_error("Failed to write parent");
            }

            // node_id no longer exists in tree
            if (!disk_manager_->free_block(node_id))
            {
                throw std::runtime_error("Failed to delete merged block");
            }
        }
        else if (node_index < parent.num_keys()) // has right sibling, merge with right
        {
            block_id_t right_id = parent.internal_children()[1];
            NodeType right;

            if (!disk_manager_->read_block(right_id, right.data))
            {
                throw std::runtime_error("Failed to read right sibling");
            }

            uint16_t separator_index = static_cast<uint16_t>(node_index);
            ;
            bool merged = false;

            if (node.is_leaf())
            {
                merged = merge_leaf_nodes(node, right, parent, separator_index);
            }
            else
            {
                merged = merge_internal_nodes(node, right, parent, separator_index);
            }

            if (!merged)
            {
                throw std::runtime_error("Failed to merge with right sibling");
            }

            if (!disk_manager_->write_block(node_id, node.data))
            {
                throw std::runtime_error("Failed to write merged node");
            }

            if (!disk_manager_->write_block(parent_id, parent.data))
            {
                throw std::runtime_error("Failed to write parent");
            }

            // right no longer exists
            if (!disk_manager_->free_block(right_id))
            {
                throw std::runtime_error("Failed to delete right sibling");
            }
        }

        // check to see if parent needs rebalancing
        rebalance_after_delete(parent_id);
    }

    // helper function of deletion - handles what to do with root node
    void handle_root_after_delete()
    {
        NodeType root;

        if (!disk_manager_->read_block(root_block_id_, root.data))
        {
            throw std::runtime_error("Failed to read root");
        }

        // root leaf is allowed to be empty
        if (root.is_leaf())
            return;

        // Internal root with keys is still valid
        if (root.num_keys() > 0)
            return;

        // internal root with 0 keys has one child - promote that child to be the new root
        block_id_t old_root_id = root_block_id_;
        block_id_t new_root_id = root.internal_children()[0];

        NodeType new_root;

        if (!disk_manager_->read_block(new_root_id, new_root.data))
        {
            throw std::runtime_error("Failed to read new root");
        }

        new_root.set_root(true);
        new_root.set_parent_id(INVALID_BLOCK_ID);

        disk_manager_->free_block(old_root_id); // free the old root block
        disk_manager_->write_block(new_root_id, new_root.data);

        root_block_id_ = new_root_id;
        if (tree_height_ > 1)
            tree_height_--;
    }

    // merges two leaf nodes and updates the parent node
    bool merge_leaf_nodes(NodeType &left, NodeType &right, NodeType &parent, uint16_t separator_index) // separator index is the index of the key separating the two children
    {
        if (!left.is_leaf() || !right.is_leaf())
            return false;

        uint16_t left_n = left.num_keys();
        uint16_t right_n = right.num_keys();

        // safety check
        if (left_n + right_n > LEAF_N)
            return false;

        key_t *left_keys = left.leaf_keys();
        RecordID *left_rids = left.leaf_rids();

        key_t *right_keys = right.leaf_keys();
        RecordID *right_rids = right.leaf_rids();

        // copy all right entries to left
        for (size_t i = 0; i < right_n; ++i)
        {
            left_keys[left_n + i] = right_keys[i];
            left_rids[left_n + i] = right_rids[i];
        }

        left.set_num_keys(left_n + right_n);

        // fix linked list pointer
        left.next_leaf() = right.next_leaf();

        // remove the separator key + child pointer from the parent
        uint16_t parent_n = parent.num_keys();

        key_t *parent_keys = parent.internal_keys();
        block_id_t *parent_children = parent.internal_children();

        for (size_t i = separator_index; i + 1 < parent_n; ++i)
        {
            parent_keys[i] = parent_keys[i + 1];
        }

        for (size_t i = separator_index + 1; i < parent_n; ++i)
        {
            parent_children[i] = parent_children[i + 1];
        }

        parent.set_num_keys(parent_n - 1);

        return true;
    }

    // merges two internal nodes and updates the parent node
    bool merge_internal_nodes(NodeType &left, NodeType &right, NodeType &parent, uint16_t separator_index)
    {
        if (left.is_leaf() || right.is_leaf())
            return false;

        uint16_t left_n = left.num_keys();
        uint16_t right_n = right.num_keys();

        // after merge, total num of keys is left + separator from parent (1) + right
        if (left_n + 1 + right_n > INTERNAL_N)
            return false;

        key_t *left_keys = left.internal_keys();
        block_id_t *left_children = left.internal_children();

        key_t *right_keys = right.internal_keys();
        block_id_t *right_children = right.internal_children();

        key_t *parent_keys = parent.internal_keys();
        block_id_t *parent_children = parent.internal_children();

        uint16_t parent_n = parent.num_keys();

        // pull parent separator down into left node
        left_keys[left_n] = parent_keys[separator_index];

        // copy right keys into left
        for (size_t i = 0; i < right_n; ++i)
        {
            left_keys[left_n + 1 + i] = right_keys[i];
        }

        // copy right children into left
        for (size_t i = 0; i <= right_n; ++i)
        {
            block_id_t child_id = right_children[i];

            left_children[left_n + 1 + i] = child_id;

            // update child's parent pointer to point to left node
            NodeType child;

            if (!disk_manager_->read_block(child_id, child.data))
            {
                throw std::runtime_error("Failed to read child during internal merge");
            }

            child.set_parent_id(left.block_id());

            if (!disk_manager_->write_block(child_id, child.data))
            {
                throw std::runtime_error("Failed to update child parent during internal merge");
            }
        }

        left.set_num_keys(left_n + 1 + right_n);

        // remove separator key and child pointer from parent
        for (size_t i = separator_index; i + 1 < parent_n; ++i)
        {
            parent_keys[i] = parent_keys[i + 1];
        }

        for (size_t i = separator_index + 1; i < parent_n; ++i)
        {
            parent_children[i] = parent_children[i + 1];
        }

        parent.set_num_keys(parent_n - 1);

        return true;
    }

    // borrows a key from a sibling leaf node
    bool borrow_from_sibling_leaf(NodeType &node, NodeType &sibling, NodeType &parent, uint16_t node_index, bool borrow_from_left) // true if borrowing from the left, false if borrowing from right
    {
        if (!node.is_leaf() || !sibling.is_leaf())
            return false;

        if (sibling.num_keys() <= min_leaf_keys())
            return false;

        key_t *node_keys = node.leaf_keys();
        RecordID *node_rids = node.leaf_rids();

        key_t *sib_keys = sibling.leaf_keys();
        RecordID *sib_rids = sibling.leaf_rids();

        uint16_t node_n = node.num_keys();
        uint16_t sib_n = sibling.num_keys();

        key_t *parent_keys = parent.internal_keys();

        if (borrow_from_left)
        {
            // make space at front of node - shift all entries to the right
            for (size_t i = node_n; i > 0; --i)
            {
                node_keys[i] = node_keys[i - 1];
                node_rids[i] = node_rids[i - 1];
            }

            // move last entry from left sibling
            node_keys[0] = sib_keys[sib_n - 1];
            node_rids[0] = sib_rids[sib_n - 1];

            node.set_num_keys(node_n + 1);
            sibling.set_num_keys(sib_n - 1);

            // node is children[node_index] so separator is keys[node_index - 1]
            parent_keys[node_index - 1] = node_keys[0];
        }
        else // borrow from right sibling
        {
            // append first entry from right sibling
            node_keys[node_n] = sib_keys[0];
            node_rids[node_n] = sib_rids[0];

            node.set_num_keys(node_n + 1);

            // Shift all entries in right sibling to the left
            for (size_t i = 0; i + 1 < sib_n; ++i)
            {
                sib_keys[i] = sib_keys[i + 1];
                sib_rids[i] = sib_rids[i + 1];
            }

            sibling.set_num_keys(sib_n - 1);

            // right sibling is children[node_index + 1] so separator is keys[node_index]
            parent_keys[node_index] = sib_keys[0];
        }

        return true;
    }

    // borrows a key from a sibling internal node
    bool borrow_from_sibling_internal(NodeType &node, NodeType &sibling, NodeType &parent, uint16_t node_index, bool borrow_from_left)
    {
        if (node.is_leaf() || sibling.is_leaf())
            return false;

        if (sibling.num_keys() <= min_internal_keys())
            return false;

        key_t *node_keys = node.internal_keys();
        block_id_t *node_children = node.internal_children();

        key_t *sib_keys = sibling.internal_keys();

        block_id_t *sib_children = sibling.internal_children();

        key_t *parent_keys = parent.internal_keys();

        uint16_t node_n = node.num_keys();
        uint16_t sib_n = sibling.num_keys();

        if (borrow_from_left)
        {
            // make room at the front of node keys
            for (size_t i = node_n; i > 0; --i)
            {
                node_keys[i] = node_keys[i - 1];
                node_children[i + 1] = node_children[i];
            }

            node_children[1] = node_children[0]; // shift first child pointer

            // Parent separator moves down into node
            node_keys[0] = parent_keys[node_index - 1];

            // left sibling's last child moves into node
            node_children[0] = sib_children[sib_n];

            // Left sibling's last key moves up to parent
            parent_keys[node_index - 1] = sib_keys[sib_n - 1];

            sibling.set_num_keys(sib_n - 1);
            node.set_num_keys(node_n + 1);

            // update moved child's parent
            NodeType moved_child;
            disk_manager_->read_block(node_children[0], moved_child.data);

            moved_child.set_parent_id(node.block_id());
            disk_manager_->write_block(moved_child.block_id(), moved_child.data);
        }
        else // borrow from right sibling
        {
            // parent separator moves down to end of node
            node_keys[node_n] = parent_keys[node_index];

            // Right sibling's first child moves into node
            node_children[node_n + 1] = sib_children[0];

            // Right sibling's first key moves up to parent
            parent_keys[node_index] = sib_keys[0];

            // Shift sibling keys left
            for (size_t i = 0; i < sib_n - 1; i++)
            {
                sib_keys[i] = sib_keys[i + 1];
                sib_children[i] = sib_children[i + 1];
            }
            sib_children[sib_n - 1] = sib_children[sib_n]; // last child pointer

            sibling.set_num_keys(sib_n - 1);
            node.set_num_keys(node_n + 1);

            // Update moved child's parent
            NodeType moved_child;
            disk_manager_->read_block(node_children[node_n + 1], moved_child.data);

            moved_child.set_parent_id(node.block_id());

            disk_manager_->write_block(moved_child.block_id(), moved_child.data);
        }

        return true;
    }

    // updates the separator key in the parent node
    void update_parent_separator(key_t key, block_id_t leaf_id, block_id_t parent_id)
    {
        if (parent_id == INVALID_BLOCK_ID)
            return; // reached root, no parent to update

        // read parent
        NodeType parent;
        disk_manager_->read_block(parent_id, parent.data);

        uint16_t num_children = parent.num_keys() + 1;
        key_t *keys = parent.internal_keys();
        block_id_t *children = parent.internal_children();

        // If the leaf is the first child, update the separator
        if (children[0] == leaf_id)
        {
            return update_parent_separator(key, parent_id, parent.parent_id());
        }

        for (uint16_t i = 1; i < num_children; ++i)
        {
            if (children[i] == leaf_id)
            {
                keys[i - 1] = key; // update separator
                disk_manager_->write_block(parent_id, parent.data);
                return;
            }
        }
    }

    // task 3: Range query for key strictly above threshold
    std::vector<RecordID> search_strictly_greater(key_t threshold, size_t &out_index_nodes_accessed)
    {
        std::vector<RecordID> results;
        disk_manager_->reset_io_counters();
        NodeType node;

        // find the first leaf node that may contain keys > threshold
        block_id_t curr_id = find_leaf_node(root_block_id_, threshold); // traverse to the leaf node

        // scan through the leaf nodes and collect keys > threshold
        while (curr_id != INVALID_BLOCK_ID)
        {
            disk_manager_->read_block(curr_id, node.data);
            uint16_t num_keys = node.num_keys();
            const key_t *keys = node.leaf_keys();
            const RecordID *rids = node.leaf_rids();

            for (uint16_t i = 0; i < num_keys; ++i)
            {
                if (keys[i] > threshold)
                {
                    block_id_t overflow_block_id = rids[i].block_id; 
                    while (overflow_block_id != INVALID_BLOCK_ID) // recursively read overflow blocks if they exist
                    {
                        OverflowNodeType overflow_node;
                        disk_manager_->read_block(overflow_block_id, overflow_node.data);
                        const RecordID *overflow_rids = overflow_node.rids();
                        for (uint16_t j = 0; j < overflow_node.num_children(); ++j)
                        {
                            results.push_back(overflow_rids[j]);
                        }
                        overflow_block_id = overflow_node.next_leaf();
                    }
                }
            }
            curr_id = node.next_leaf();
        }

        out_index_nodes_accessed = disk_manager_->get_unique_blocks_accessed();
        return results;
    }

    // task 3: Delete all keys strictly above threshold
    size_t delete_strictly_greater(key_t threshold)
    {
        // Collect all leaf nodes that have keys > threshold
        block_id_t curr_id = root_block_id_;
        NodeType node;

        while (true)
        {
            disk_manager_->read_block(curr_id, node.data);
            if (node.is_leaf())
                break;

            const key_t *keys = node.internal_keys();
            const block_id_t *children = node.internal_children();
            uint16_t idx = 0;
            while (idx < node.num_keys() && threshold >= keys[idx])
            {
                idx++;
            }
            curr_id = children[idx];
        }

        size_t deleted_count = 0;
        // Scan leaves and filter in-place
        while (curr_id != INVALID_BLOCK_ID)
        {
            disk_manager_->read_block(curr_id, node.data);
            uint16_t old_keys = node.num_keys();
            key_t *keys = node.leaf_keys();
            RecordID *rids = node.leaf_rids();

            uint16_t write_idx = 0;
            for (uint16_t i = 0; i < old_keys; ++i)
            {
                if (keys[i] <= threshold)
                {
                    keys[write_idx] = keys[i];
                    rids[write_idx] = rids[i];
                    write_idx++;
                }
                else
                {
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

    // task 2 reporting
    void report_task_2_statistics() const
    {
        std::cout << "\n========================================\n";
        std::cout << "         TASK 2: B+ TREE INDEX          \n";
        std::cout << "========================================\n";
        std::cout << "Parameter n (Internal Nodes): " << INTERNAL_N << " keys (max " << INTERNAL_N + 1 << " pointers)\n";
        std::cout << "Parameter n (Leaf Nodes):     " << LEAF_N << " records/keys\n";
        std::cout << "Total Number of Nodes:        " << total_nodes_ << "\n";
        std::cout << "Number of Levels (Height):    " << tree_height_ << "\n";
        std::cout << "Content of Root Node (Keys):  ";
        print_root_keys();
        std::cout << "\n========================================\n\n";
    }

    void print_root_keys() const
    {
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data);
        uint16_t num_keys = root.num_keys();

        std::cout << "[";
        if (root.is_leaf())
        {
            const key_t *keys = root.leaf_keys();
            for (uint16_t i = 0; i < num_keys; ++i)
            {
                std::cout << std::fixed << std::setprecision(3) << keys[i];
                if (i + 1 < num_keys)
                    std::cout << ", ";
            }
        }
        else
        {
            const key_t *keys = root.internal_keys();
            for (uint16_t i = 0; i < num_keys; ++i)
            {
                std::cout << std::fixed << std::setprecision(3) << keys[i];
                if (i + 1 < num_keys)
                    std::cout << ", ";
            }
        }
        std::cout << "] (" << num_keys << " keys)";
    }

    void print_tree_structure() const
    {
        std::cout << "\nB+ Tree Structure:\n";
        print_tree_recursive(root_block_id_, 0);
        std::cout << "\n";
    }

void print_tree_recursive(
    block_id_t node_id,
    size_t depth = 0) const
{
    NodeType node;

    if (!disk_manager_->read_block(
            node_id,
            node.data))
    {
        std::cout
            << std::string(depth * 4, ' ')
            << "[Failed to read block "
            << node_id
            << "]\n";

        return;
    }

    std::string indent(
        depth * 4,
        ' ');

    std::cout
        << indent
        << "Block "
        << node_id;

    if (node.is_root())
        std::cout << " [ROOT]";

    if (node.is_leaf())
        std::cout << " [LEAF]";
    else
        std::cout << " [INTERNAL]";

    std::cout
        << " parent="
        << node.parent_id()
        << " keys=";

    // ========================================
    // LEAF NODE
    // ========================================

    if (node.is_leaf())
    {
        const key_t *keys =
            node.leaf_keys();
            const RecordID *children =
            node.leaf_rids();

        std::cout << "[";

        for (uint16_t i = 0;
             i < node.num_keys();
             ++i)
        {
            std::cout << keys[i];

            if (i + 1 < node.num_keys())
                std::cout << ", ";
        }

        std::cout << "]";

        std::cout
            << " next_leaf="
            << node.next_leaf();

        // ----------------------------------------
        // Traverse overflow blocks
        // ----------------------------------------

    for (size_t i = 0; i < node.num_keys(); ++i)
    {
        size_t overflow_block_count = 0;
        size_t overflow_entry_count = 0;

        block_id_t overflow_id =
            children[i].block_id;

        while (overflow_id != INVALID_BLOCK_ID)
        {
            OverflowNodeType overflow;

            if (!disk_manager_->read_block(
                    overflow_id,
                    overflow.data))
            {
                std::cout
                    << " [failed to read overflow block "
                    << overflow_id
                    << "]";

                break;
            }

            ++overflow_block_count;

            overflow_entry_count +=
                overflow.num_children();

            overflow_id =
                overflow.next_leaf();
        }

        std::cout
            << " overflow_blocks="
            << overflow_block_count
            << " overflow_entries="
            << overflow_entry_count;

        std::cout << "\n";

        return;}
    }

    // ========================================
    // INTERNAL NODE
    // ========================================

    const key_t *keys =
        node.internal_keys();

    std::cout << "[";

    for (uint16_t i = 0;
         i < node.num_keys();
         ++i)
    {
        std::cout << keys[i];

        if (i + 1 < node.num_keys())
            std::cout << ", ";
    }

    std::cout << "]\n";

    const block_id_t *children =
        node.internal_children();

    uint16_t num_children =
        node.num_keys() + 1;

    for (uint16_t i = 0;
         i < num_children;
         ++i)
    {
        std::cout
            << indent
            << "  child["
            << i
            << "] -> "
            << children[i]
            << "\n";

        print_tree_recursive(
            children[i],
            depth + 1);
    }
}

private:
    std::unique_ptr<DiskManager> disk_manager_;
    block_id_t root_block_id_{0};
    size_t tree_height_{1};
    size_t total_nodes_{1};

    // finds the leaf node of the given key - recursive traversal
    block_id_t find_leaf_node(block_id_t curr_id, key_t key)
    {
        NodeType node;
        disk_manager_->read_block(curr_id, node.data);

        if (node.is_leaf())
        {
            return curr_id;
        }

        uint16_t num_keys = node.num_keys();
        const key_t *keys = node.internal_keys();
        const block_id_t *children = node.internal_children();

        uint16_t i = 0;
        while (i < num_keys && key >= keys[i]) // while keys are less than or equal to the target key, move to the next child
        {
            i++;
        }
        return find_leaf_node(children[i], key); // goes to next level
    }

    // insert key into leaf node in sorted order
    void insert_into_leaf_sorted(NodeType &leaf, key_t key, const RecordID &rid)
    {
        uint16_t n = leaf.num_keys();
        key_t *keys = leaf.leaf_keys();
        RecordID *rids = leaf.leaf_rids();
        OverflowNodeType overflow_leaf;
        // binary search the keys - find first position where inserted key < key
        key_t *pos_ptr = std::lower_bound(keys, keys + n, key);

        size_t insert_pos = static_cast<size_t>(pos_ptr - keys);

        if (key == keys[insert_pos]) // if duplicate key, can insert into overflow leaf
        {
            disk_manager_->read_block(rids[insert_pos].block_id, overflow_leaf.data);

            while (overflow_leaf.next_leaf() != INVALID_BLOCK_ID) // traverse to the last overflow leaf
            {
                disk_manager_->read_block(overflow_leaf.next_leaf(), overflow_leaf.data);
            }
            
            if (!overflow_leaf.insert_rid(rid))
            { // if fails to insert rid, means leaf is full, need to create a new overflow leaf
                OverflowNodeType new_overflow_leaf;
                new_overflow_leaf.set_next_leaf(INVALID_BLOCK_ID);
                new_overflow_leaf.set_block_id(disk_manager_->allocate_block());
                new_overflow_leaf.insert_rid(rid);
                new_overflow_leaf.set_parent_id(leaf.block_id());
                disk_manager_->write_block(new_overflow_leaf.block_id(), new_overflow_leaf.data);

                // update the next pointer of the current overflow leaf
                overflow_leaf.set_next_leaf(new_overflow_leaf.block_id());
                disk_manager_->write_block(overflow_leaf.block_id(), overflow_leaf.data);
            }
            else {
                disk_manager_->write_block(overflow_leaf.block_id(), overflow_leaf.data);
            }
        }
        else
        { // new key, check if leaf has space
            // allocate an overflow leaf for the new key
            
            overflow_leaf.set_block_id(disk_manager_->allocate_block());
            overflow_leaf.set_next_leaf(INVALID_BLOCK_ID);
            overflow_leaf.insert_rid(rid);
            overflow_leaf.set_parent_id(leaf.block_id());
            disk_manager_->write_block(overflow_leaf.block_id(), overflow_leaf.data);

            // record id of the overflow leaf
            RecordID overflow_rid;
            overflow_rid.block_id = overflow_leaf.block_id();

            if (n < LEAF_N) // if leaf has space, insert in sorted order
            {
                // shift everything 1 pos to the right
                for (size_t i = n; i > insert_pos; --i)
                {
                    keys[i] = keys[i - 1];
                    rids[i] = rids[i - 1];
                }

                // insert the key and pointer
                keys[insert_pos] = key;
                rids[insert_pos] = overflow_rid;

                leaf.set_num_keys(n + 1);
                disk_manager_->write_block(leaf.block_id(), leaf.data);
            }
            else
            { // leaf is full, need to split and insert
                split_and_insert_leaf(leaf, key, overflow_rid);
            }
        }
    }

    // split the leaf node and insert the new key and record pointer
    void split_and_insert_leaf(NodeType &leaf, key_t key, const RecordID &overflow_rid)
    {
        uint16_t n = leaf.num_keys();

        key_t *l_keys = leaf.leaf_keys();
        RecordID *l_rids = leaf.leaf_rids();

        size_t insert_pos = static_cast<size_t>(std::upper_bound(l_keys, l_keys + n, key) - l_keys);

        size_t total = static_cast<size_t>(n) + 1;
        size_t split = (total + 1) / 2;

        size_t right_count = total - split;

        // allocate right leaf, using current leaf as left leaf
        NodeType right_leaf;

        block_id_t right_id = disk_manager_->allocate_block();
        total_nodes_++;

        right_leaf.set_leaf(true);
        right_leaf.set_block_id(right_id);
        right_leaf.set_parent_id(leaf.parent_id());

        // if new key belongs to right leaf
        if (insert_pos >= split)
        {
            leaf.set_num_keys(static_cast<uint16_t>(split)); // left leaf keeps first half of keys (logical deletion)
            right_leaf.set_num_keys(static_cast<uint16_t>(right_count));

            for (size_t i = 0; i < right_count; ++i)
            {
                // position in the combined array
                size_t merged_pos = split + i;

                if (merged_pos < insert_pos)
                {
                    // key comes directly from old leaf
                    right_leaf.leaf_keys()[i] = l_keys[merged_pos];
                    right_leaf.leaf_rids()[i] = l_rids[merged_pos];
                }
                else if (merged_pos == insert_pos)
                {
                    // insert new key here
                    right_leaf.leaf_keys()[i] = key;
                    right_leaf.leaf_rids()[i] = overflow_rid;
                }
                else
                {
                    // after insertion point, old keys are shifted by one
                    right_leaf.leaf_keys()[i] = l_keys[merged_pos - 1];
                    right_leaf.leaf_rids()[i] = l_rids[merged_pos - 1];
                }
            }
        }
        else // new key belongs to left leaf
        {
            right_leaf.set_num_keys(static_cast<uint16_t>(right_count));

            // shift keys into right leaf
            for (size_t i = 0; i < right_count; ++i)
            {
                size_t old_pos = (split - 1) + i;

                right_leaf.leaf_keys()[i] = l_keys[old_pos];
                right_leaf.leaf_rids()[i] = l_rids[old_pos];
            }

            // shift keys in left leaf to make space for new key
            for (size_t i = split - 1; i > insert_pos; --i)
            {
                l_keys[i] = l_keys[i - 1];
                l_rids[i] = l_rids[i - 1];
            }

            // insert the new key
            l_keys[insert_pos] = key;
            l_rids[insert_pos] = overflow_rid;

            // set the total number of keys (logical deletion)
            leaf.set_num_keys(static_cast<uint16_t>(split));
        }

        // update sibling chain (left's next leaf assigned to right)
        right_leaf.next_leaf() = leaf.next_leaf();
        leaf.next_leaf() = right_id;
        leaf.set_leaf(true);
        right_leaf.set_leaf(true);

        // write both leaves
        disk_manager_->write_block(leaf.block_id(), leaf.data);
        disk_manager_->write_block(right_id, right_leaf.data);

        // insert the new leaf into parent
        key_t push_key = right_leaf.leaf_keys()[0];
        insert_into_parent(leaf.block_id(), push_key, right_id);
    }

    // inserts a new key into the parent node after a split
    void insert_into_parent(block_id_t left_id, key_t key, block_id_t right_id)
    {
        NodeType left;
        disk_manager_->read_block(left_id, left.data);

        if (left_id == root_block_id_) // if the left node is the root, create new root
        {
            NodeType new_root;
            block_id_t new_root_id = disk_manager_->allocate_block();
            total_nodes_++;

            new_root.set_leaf(false);
            new_root.set_root(true);
            new_root.set_block_id(new_root_id);
            new_root.set_parent_id(INVALID_BLOCK_ID);
            new_root.set_num_keys(1);

            new_root.internal_keys()[0] = key;
            new_root.internal_children()[0] = left_id;
            new_root.internal_children()[1] = right_id;

            NodeType right;
            disk_manager_->read_block(right_id, right.data);
            left.set_root(false);
            left.set_parent_id(new_root_id);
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

        if (parent.num_keys() < INTERNAL_N) // if the parent isn't full
        {
            insert_into_internal_sorted(parent, key, right_id);
            disk_manager_->write_block(parent_id, parent.data);
        }
        else
        {
            split_and_insert_internal(parent, key, right_id);
        }
    }

    void insert_into_internal_sorted(NodeType &node, key_t key, block_id_t right_child)
    {
        uint16_t n = node.num_keys();
        key_t *keys = node.internal_keys();
        block_id_t *children = node.internal_children();

        // use binary search to find the position to insert the new key
        key_t *pos_ptr = std::upper_bound(keys, keys + n, key);
        size_t insert_pos = static_cast<size_t>(pos_ptr - keys);

        for (size_t i = n; i > insert_pos; --i) // only shift keys and children after the insert position
        {
            keys[i] = keys[i - 1];
            children[i + 1] = children[i];
        }

        // insert new key + child
        keys[insert_pos] = key;
        children[insert_pos + 1] = right_child;

        node.set_num_keys(n + 1);
    }

    void split_and_insert_internal(NodeType &parent, key_t key, block_id_t right_child)
    {
        uint16_t n = parent.num_keys();

        key_t *p_keys = parent.internal_keys();
        block_id_t *p_children = parent.internal_children();

        // find insertion position (binary search)
        size_t insert_pos = static_cast<size_t>(std::upper_bound(p_keys, p_keys + n, key) - p_keys);
        size_t total_keys = static_cast<size_t>(n) + 1;

        // median key is pushed up to the parent of these nodes
        size_t median_idx = total_keys / 2;

        // right internal node gets keys after the median, excluding median
        size_t right_key_count = total_keys - median_idx - 1;

        // helper to mock create a merged list of keys
        auto merged_key = [&](size_t index) -> key_t
        {
            if (index < insert_pos)
            {
                return p_keys[index];
            }

            if (index == insert_pos)
            {
                return key;
            }

            return p_keys[index - 1];
        };

        // helper to mock create a merged list of children
        auto merged_child = [&](size_t index) -> block_id_t
        {
            if (index <= insert_pos)
            {
                return p_children[index];
            }

            if (index == insert_pos + 1)
            {
                return right_child;
            }

            return p_children[index - 1];
        };

        // save the pushed key
        key_t push_key = merged_key(median_idx);

        // allocate new right internal node
        NodeType right_internal;

        block_id_t right_id = disk_manager_->allocate_block();
        total_nodes_++;

        right_internal.set_leaf(false);
        right_internal.set_root(false);

        right_internal.set_block_id(right_id);
        right_internal.set_parent_id(parent.parent_id());

        right_internal.set_num_keys(static_cast<uint16_t>(right_key_count));

        // copy right node first
        for (size_t i = 0; i < right_key_count; ++i)
        {
            size_t merged_pos = median_idx + 1 + i;

            right_internal.internal_keys()[i] = merged_key(merged_pos);
            right_internal.internal_children()[i] = merged_child(merged_pos);
        }

        right_internal.internal_children()[right_key_count] = merged_child(median_idx + 1 + right_key_count); // last child

        // copy left node if the insert position is before the median
        if (insert_pos < median_idx)
        {
            // shift keys and children right till insert pos
            for (size_t i = median_idx - 1; i > insert_pos; --i)
            {
                p_keys[i] = p_keys[i - 1];
                p_children[i + 1] = p_children[i];
            }

            p_keys[insert_pos] = key;
            p_children[insert_pos + 1] = right_child;
        }

        // set the num of keys for the left node
        parent.set_num_keys(static_cast<uint16_t>(median_idx));

        // all children from the right internal node needs to have their parent updated
        for (size_t i = 0; i <= right_key_count; ++i)
        {
            block_id_t child_id = right_internal.internal_children()[i];

            NodeType child;

            disk_manager_->read_block(child_id, child.data);

            child.set_parent_id(right_id);

            disk_manager_->write_block(child_id, child.data);
        }

        // write both left and right internal nodes
        disk_manager_->write_block(parent.block_id(), parent.data);

        disk_manager_->write_block(right_id, right_internal.data);

        // insert the pushed key into the parent of the split internal node
        insert_into_parent(parent.block_id(), push_key, right_id);
    }

    // delete key-pointer from leaf node in sorted order
    void delete_from_leaf_sorted(NodeType &leaf, key_t key, const RecordID &rid, size_t key_pos = static_cast<size_t>(-1))
    {
        uint16_t n = leaf.num_keys();
        key_t *keys = leaf.leaf_keys();
        RecordID *rids = leaf.leaf_rids();

        if (key_pos == static_cast<size_t>(-1))
        {
            // find the position of the key to delete
            // binary search the keys - find first position where deleted key >= key
            key_t *pos_ptr = std::lower_bound(keys, keys + n, key);
            key_pos = static_cast<size_t>(pos_ptr - keys);

            for (size_t i = key_pos; i < n; ++i)
            {
                if (rids[i] == rid)
                {
                    key_pos = i;
                    break;
                }
                if (keys[i] > key)
                {
                    return; // key not found
                }
            }
        }

        // shift everything 1 pos to the left
        for (size_t i = key_pos; i < (n - 1); i++)
        {
            keys[i] = keys[i + 1];
            rids[i] = rids[i + 1];
        }

        leaf.set_num_keys(n - 1);
    }

    void delete_overflow_blocks(block_id_t overflow_block_id)
    {
        while (overflow_block_id != INVALID_BLOCK_ID)
        {
            OverflowNodeType overflow_node;
            disk_manager_->read_block(overflow_block_id, overflow_node.data);
            block_id_t next_overflow = overflow_node.next_leaf();
            disk_manager_->free_block(overflow_block_id);
            total_nodes_--;
            overflow_block_id = next_overflow;
        }
    }

    // find height + total nodes from a tree
    void compute_tree_metrics()
    {
        tree_height_ = 0;
        block_id_t curr = root_block_id_;
        NodeType node;
        while (curr != INVALID_BLOCK_ID)
        {
            tree_height_++;
            disk_manager_->read_block(curr, node.data);
            if (node.is_leaf()) // once at leaf, break
                break;
            curr = node.internal_children()[0];
        }
        total_nodes_ = disk_manager_->get_active_blocks();
    }

    void rebalance_tree_after_range_deletion()
    {
        // If root becomes an internal node with 0 keys (e.g. collapsed), child becomes new root
        NodeType root;
        disk_manager_->read_block(root_block_id_, root.data);
        if (!root.is_leaf() && root.num_keys() == 0)
        {
            root_block_id_ = root.internal_children()[0];
            NodeType new_root;
            disk_manager_->read_block(root_block_id_, new_root.data);
            new_root.set_parent_id(INVALID_BLOCK_ID);
            disk_manager_->write_block(root_block_id_, new_root.data);
            tree_height_--;
        }
        compute_tree_metrics();
    }

    // finds the root block
    block_id_t find_root_block()
    {
        size_t total_blocks =
            disk_manager_->get_total_blocks();

        for (block_id_t block_id = 0;
             block_id < total_blocks;
             ++block_id)
        {
            NodeType node;

            if (!disk_manager_->read_block(
                    block_id,
                    node.data))
            {
                continue;
            }

            if (node.is_root())
            {
                return block_id;
            }
        }

        return INVALID_BLOCK_ID;
    }

    size_t min_leaf_keys() const
    {
        return (LEAF_N + 1) / 2;
    }

    size_t min_internal_keys() const
    {
        return INTERNAL_N / 2;
    }
};

#endif // BPLUS_TREE_HPP

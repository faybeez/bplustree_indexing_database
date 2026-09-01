# SC3020 / CZ4031 Project 1: Assignment Mapping & Team Guide

This document is the master cross-reference guide for all group members, explaining **how every requirement in the assignment PDF is answered by our codebase**, which commands to run, which code files implement each requirement, and which exact numbers to write in your report and presentation slides.

---

## 1. Quick Start for Team Members (60 Seconds)

To compile and run the entire project on any computer:

```powershell
# 1. Compile with g++ (zero dependencies needed)
g++ -std=c++17 -O3 -static -static-libgcc -static-libstdc++ -Iinclude src/disk_manager.cpp src/main.cpp -o sc3020_project.exe

# 2. Run Tasks 1, 2, and 3 (Default: Block Size = 400 B)
.\sc3020_project.exe --block-size 400

# 3. Run the Comprehensive Ablation Study (Multi-Block Sizes & Duplicate Architectures)
.\sc3020_project.exe --ablation
```

---

## 2. PDF Requirement-by-Requirement Mapping

### Task 1: Storage Component
> **PDF Instruction**: *"Describe the content of a record, a block, and a database file; Report the following statistics: the size of a record; the number of records; the number of records stored in a block; the number of blocks for storing the data;"*

| Item | Where in Codebase | What to Write in Report / Slides |
|---|---|---|
| **Content of a Record** | [`include/record.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/record.hpp) | Fixed-length 36-byte struct (4-byte aligned). Contains `game_date_est[10]`, `home_team_wins`, `team_id_home`, `fg_pct_home` (key), `ft_pct_home`, `fg3_pct_home`, `pts_home`, `ast_home`, `reb_home`. |
| **Content of a Block** | [`include/block.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/block.hpp) | 8-byte header (`num_records`, `block_id`, reserved) + slot tombstone bitmap + records array. Strictly unspanned. |
| **Content of a Database File** | [`include/disk_manager.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/disk_manager.hpp) | Contiguous sequence of fixed-size binary blocks on disk (`data_disk_400.bin`), accessed via `block_id * BLOCK_SIZE`. |
| **Size of a Record** | `sizeof(Record)` | **36 bytes** |
| **Number of Records** | `sm.get_total_records()` | **26,651 records** |
| **Records Stored in a Block** | `Block<400>::MAX_RECORDS` | **10 records** ($\lfloor (400 - 8 - 2)/36 \rfloor = 10$) |
| **Number of Blocks for Data** | `sm.get_disk_manager()->get_total_blocks()` | **2,666 blocks** ($\lceil 26,651 / 10 \rceil = 2,666$) |
| **Storage Theory & Rationale** | [`docs/storage_organization_theory.md`](file:///c:/Users/user/Projects/2026/sc3020-project-1/docs/storage_organization_theory.md) | In-depth theory on Unspanned Records, Heap File organization, and the 3 canonical field-packing cases. |

---

### Task 2: B+ Tree Indexing Component
> **PDF Instruction**: *"Build a B+ tree on the data described in Task 1 with the attribute 'FG_PCT_home' as the key. Report the following statistics: the parameter n of the B+ tree; the number of nodes of the B+ tree; the number of levels of the B+ tree; the content of the root node (only the keys);"*

| Item | Where in Codebase | What to Write in Report / Slides |
|---|---|---|
| **B+ Tree Architecture** | [`include/bplus_tree.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/bplus_tree.hpp) | Fully on-disk B+ tree. Internal nodes contain child block pointers; leaf nodes contain record pointers (`RecordID{block_id, slot_id}`) and sibling pointers. Built via iterative insertion. |
| **Parameter $n$** | `tree.get_internal_n()`, `tree.get_leaf_n()` | • **Internal nodes ($n_{\text{internal}}$)**: **47 keys** (max 48 pointers)<br>• **Leaf nodes ($n_{\text{leaf}}$)**: **31 records/keys** |
| **Number of Nodes** | `tree.get_total_nodes()` | **1,596 on-disk nodes** |
| **Number of Levels (Height)** | `tree.get_tree_height()` | **3 levels** (Root $\to$ Intermediate $\to$ Leaf) |
| **Content of Root Node** | `tree.print_root_keys()` | Exactly **47 keys**: `[0.354, 0.370, 0.380, 0.388, 0.395, 0.400, 0.405, 0.411, 0.414, 0.418, 0.421, 0.425, 0.427, 0.430, 0.432, 0.436, 0.439, 0.443, 0.446, 0.448, 0.451, 0.453, 0.456, 0.459, 0.462, 0.465, 0.467, 0.470, 0.473, 0.476, 0.479, 0.482, 0.487, 0.489, 0.494, 0.500, 0.500, 0.506, 0.511, 0.517, 0.521, 0.527, 0.533, 0.542, 0.551, 0.563, 0.580]` |

---

### Task 3: Query, Deletion & Comparison
> **PDF Instruction**: *"Delete those movies [games] with the attribute 'FG_PCT_home' strictly above 0.5 using the B+ tree. Report: index nodes accessed; data blocks accessed; games deleted; average of 'FG_PCT_home'; running time of retrieval; data blocks accessed by linear scan and running time; updated B+ tree statistics (nodes, levels, root keys)."*

| Item | Where in Codebase | What to Write in Report / Slides |
|---|---|---|
| **3-Phase Pipeline Rationale** | [`docs/design_decisions.md`](file:///c:/Users/user/Projects/2026/sc3020-project-1/docs/design_decisions.md) (Sec 7) | Benchmark Linear Scan on clean disk $\to$ Benchmark B+ Tree Retrieval on clean disk $\to$ Commit Deletions. Prevents corrupted baselines. |
| **Index Nodes Accessed** | `tree.search_strictly_greater()` | **343 nodes** |
| **Data Blocks Accessed** | `unique_data_blocks.size()` | **2,434 blocks** (unique cached) / 6,054 uncached |
| **Number of Games Deleted** | `sm.delete_record()` | **6,054 games** |
| **Average of `FG_PCT_home`** | Calculated across returned records | **0.536966** (matches ground truth) |
| **Retrieval Running Time** | High-resolution clock measurement | **~1.58 ms to 3.22 ms** |
| **Linear Scan Data Blocks** | `linear_res.blocks_accessed` | **2,666 blocks** |
| **Linear Scan Running Time** | `linear_res.duration_ms` | **~10.87 ms to 22.97 ms** (**~7x slower than B+ Tree**) |
| **Updated Tree Nodes** | `tree.get_total_nodes()` post-delete | **1,596 nodes** |
| **Updated Tree Levels** | `tree.get_tree_height()` post-delete | **3 levels** |
| **Updated Root Keys** | `tree.print_root_keys()` post-delete | Root keys array after rebalancing |

---

### Ablation Study (For High Report Distinction)
> **PDF Note 3**: *"For the presentation of the experimental results, please present them in the form of tables for easier checking."*

* **Sensitivity Analysis (Table 1)**: Evaluates $B \in \{100\text{B}, 200\text{B}, 400\text{B}, 512\text{B}, 1024\text{B}, 2048\text{B}, 4096\text{B}\}$. Proves how larger block sizes compress tree height from 6 levels down to 2 levels and cut I/O by 98.6%.
* **Architecture Ablation (Table 2)**: Standard Duplicate Keys (Approach A) vs. Inverted Bucket Lists (Approach B). Demonstrates how handling 98.63% duplicate keys via bucket lists shrinks the B+ tree from 1,596 nodes down to just 12 nodes.
* Complete tables available in: [`results/EXPERIMENTAL_RESULTS.md`](file:///c:/Users/user/Projects/2026/sc3020-project-1/results/EXPERIMENTAL_RESULTS.md).

---

## 3. Checklist for Written Report & Presentation Video

### For the Written Report ($\le 20$ pages):
- [ ] Page 1: Student names, IDs, individual contributions table.
- [ ] Page 1: Private OneDrive / Google Drive URL (with access permissions granted).
- [ ] Page 1: Generative AI tool declaration (template in `README.md`).
- [ ] Section 2 (Storage Design): Cite [`docs/storage_organization_theory.md`](file:///c:/Users/user/Projects/2026/sc3020-project-1/docs/storage_organization_theory.md) for Unspanned records, Heap File, and Case 1 fixed-length packing.
- [ ] Section 3 (B+ Tree Design): Include parameter $n$ formulas and leaf vs internal node diagrams.
- [ ] Section 4 (Results): Include Task 1, 2, 3 result tables and the two Ablation study tables from `results/EXPERIMENTAL_RESULTS.md`.

### For the 10-Minute Video:
- [ ] Human voice recording (strictly no AI voices as per PDF policy).
- [ ] Code walkthrough: Show `Record`, `Block`, `DiskManager`, `BPlusTree`.
- [ ] Terminal demonstration:
  1. `.\sc3020_project.exe --block-size 400`
  2. `.\sc3020_project.exe --ablation`
  3. Show custom flag demo: `.\sc3020_project.exe --block-size 200 --threshold 0.6`

# SC3020 / CZ4031 Project 1: Experimental Results & Verification Report

This document records the exact experimental outputs produced by running `sc3020_project.exe` on `games.txt`. Group members can refer to this document for verification and directly copy tables and numbers into the final project report.

---

## 1. Primary Benchmark Results (Block Size = 400 Bytes)
*Raw console output generated in*: [`results/task1_2_3_results.txt`](file:///c:/Users/user/Projects/2026/sc3020-project-1/results/task1_2_3_results.txt)  
*Command executed*: `.\sc3020_project.exe --block-size 400`

### Task 1: Storage Component
| Metric | Reported Value | Notes / Derivation |
|---|---|---|
| **Block Size ($B$)** | **400 bytes** | Primary assignment baseline |
| **Record Size** | **36 bytes** | Naturally 4-byte aligned fixed-length record |
| **Total Number of Records** | **26,651 records** | Matches total non-header lines in `games.txt` |
| **Records per Block** | **10 records** | $\lfloor (400 - 8\text{ byte header}) / 36 \rfloor = \lfloor 392 / 36 \rfloor = 10$ |
| **Total Data Blocks** | **2,666 blocks** | $\lceil 26,651 / 10 \rceil = 2,666$ blocks |
| **Simulated Disk File Size** | **1,041.41 KB** (~1.02 MB) | $2,666 \times 400\text{ bytes}$ |

---

### Task 2: B+ Tree Indexing Component
| Metric | Reported Value | Notes / Derivation |
|---|---|---|
| **Parameter $n$ (Internal Nodes)** | **47 keys** | Max 48 child pointers: $\lfloor (400 - 20) / 8 \rfloor = 47$ |
| **Parameter $n$ (Leaf Nodes)** | **31 records/keys** | $\lfloor (400 - 24) / 12 \rfloor = 31$ |
| **Total Index Nodes** | **1,596 on-disk blocks** | Iteratively constructed on disk |
| **Number of Levels (Height)** | **3 levels** | Root $\to$ Intermediate $\to$ Leaf |
| **Content of Root Node (47 Keys)** | See array below | Range: $[0.354, 0.580]$ |

```
Root Keys (47 keys):
[0.354, 0.370, 0.380, 0.388, 0.395, 0.400, 0.405, 0.411, 0.414, 0.418, 
 0.421, 0.425, 0.427, 0.430, 0.432, 0.436, 0.439, 0.443, 0.446, 0.448, 
 0.451, 0.453, 0.456, 0.459, 0.462, 0.465, 0.467, 0.470, 0.473, 0.476, 
 0.479, 0.482, 0.487, 0.489, 0.494, 0.500, 0.500, 0.506, 0.511, 0.517, 
 0.521, 0.527, 0.533, 0.542, 0.551, 0.563, 0.580]
```

---

### Task 3: Query & Deletion Benchmark (`FG_PCT_home > 0.5`)
| Metric | Reported Value | Baseline Comparison |
|---|---|---|
| **Index Nodes Accessed** | **343 nodes** | Traversal + leaf sibling chain scan |
| **Data Blocks Accessed** | **2,434 blocks** (unique) | 6,054 uncached record fetches |
| **Number of Games Deleted** | **6,054 games** | 100% ground-truth match |
| **Average `FG_PCT_home` Returned** | **0.536966** | Matches mathematical average |
| **B+ Tree Retrieval Time** | **~1.58 ms** | Fast index search |
| **Linear Scan Data Blocks Accessed** | **2,666 blocks** | Scans every data block sequentially |
| **Linear Scan Running Time** | **~10.87 ms** | **~6.87x slower than B+ Tree** |
| **Updated B+ Tree Nodes** | **1,596 nodes** | Post-deletion occupancy |
| **Updated B+ Tree Levels** | **3 levels** | Structure preserved |

---

## 2. Comprehensive Ablation Study Results
*Raw console output generated in*: [`results/ablation_study_results.txt`](file:///c:/Users/user/Projects/2026/sc3020-project-1/results/ablation_study_results.txt)  
*Command executed*: `.\sc3020_project.exe --ablation`

### Table 1: Multi-Block Size Sensitivity Analysis (Approach A: Standard B+ Tree)
| Block Size ($B$) | Records / Block | Total Data Blocks | Tree Height | Total Index Nodes | Index Nodes Accessed | Linear Scan Time | B+ Tree Retrieval Time |
|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| **100 B** | 2 | 13,326 | 6 | 10,191 | 1,943 | 103.57 ms | 16.65 ms |
| **200 B** | 5 | 5,331 | 4 | 3,899 | 817 | 42.01 ms | 7.05 ms |
| **400 B** | 10 | 2,666 | 3 | 1,596 | 343 | 20.86 ms | 3.23 ms |
| **512 B** | 13 | 2,051 | 3 | 1,234 | 265 | 16.31 ms | 2.33 ms |
| **1024 B** | 28 | 952 | 3 | 539 | 116 | 7.77 ms | 2.00 ms |
| **2048 B** | 56 | 476 | 2 | 241 | 55 | 3.83 ms | 0.61 ms |
| **4096 B** | 113 | 236 | 2 | 116 | 27 | 1.95 ms | **0.30 ms** |

#### Key Insights for Report:
1. **Tree Height vs. Block Size**: Increasing block size from 100B to 2,048B/4,096B causes the B+ tree height to drop from **6 levels down to just 2 levels**. Total index nodes shrink from 10,191 blocks down to **only 116 blocks**!
2. **I/O Reduction**: Index nodes accessed during range queries drop from 1,943 nodes to **only 27 nodes** (a **98.6% I/O reduction**).
3. **Diminishing Returns**: At 2,048B and 4,096B, tree height stays constant at 2 levels (since height cannot drop below 2 without the root being a leaf). However, linear scan and range retrieval times continue to benefit from reduced OS system call overhead.

---

### Table 2: Duplicate Keys Architecture Comparison ($B = 400\text{ B}$)
| Metric | Approach A (Standard Duplicate Keys) | Approach B (Inverted Bucket List) | Advantage / Takeaway |
|---|:---:|:---:|---|
| **Indexed Keys** | 26,552 keys | **363 unique keys** | Only unique keys stored in tree |
| **B+ Tree Nodes** | 1,596 nodes | **12 nodes** (+ 774 bucket blocks) | Index tree size reduced by **99.2%** |
| **Tree Height (Levels)** | 3 levels | **2 levels** | Shallower, more compact tree |
| **Index Nodes Accessed** | 343 nodes | **6 nodes** (+ 228 bucket blocks) | Only 6 B+ tree index nodes touched |
| **Matching Records Returned** | 6,054 records | 6,054 records | 100% consistent ground truth |
| **Retrieval Time** | 3.12 ms | **2.21 ms** | **~29% faster retrieval** |

#### Key Insights for Report:
* Because `games.txt` has a **98.63% duplicate ratio** on `FG_PCT_home`, storing duplicate keys directly in the leaves (Approach A) inflates the tree to 1,596 nodes across 3 levels.
* Approach B (Inverted Bucket List) exploits the empirical fact that only 363 unique keys exist, compressing the B+ tree down to **only 12 nodes** and a height of **2 levels**.

---

## 3. How Collaborators Can Re-Generate These Results

Run the following commands in PowerShell from the project root:

```powershell
# 1. Re-generate Task 1, 2, 3 results file
.\sc3020_project.exe --block-size 400 | Out-File -Encoding utf8 results/task1_2_3_results.txt

# 2. Re-generate Ablation study results file
.\sc3020_project.exe --ablation | Out-File -Encoding utf8 results/ablation_study_results.txt
```

# Architectural Design Decisions & Rationale
**Course**: SC3020 / CZ4031 — Database System Principles  
**Project**: Project 1 — Storage and B+ Tree Indexing Engine  
**Dataset**: NBA Games Statistics (2003–2022)  

---

## Executive Summary
This document records every architectural decision, design choice, and mathematical rationale made for the design and implementation of the database storage and B+ tree indexing engine. Every decision is grounded in empirical analysis of the `games.txt` dataset and database first principles.

---

## Decision Log & Comprehensive Rationale

### 1. Implementation Language: Modern C++ (C++17/20)

* **Decision**: Implement the core storage engine, B+ tree, and benchmark runner in Modern C++.
* **Rationale vs. Alternatives**:
  * **vs. Pure C**:
    - *Zero-Cost Abstractions*: C++ templates allow compile-time parametrization of Block Size (e.g., `template <size_t BLOCK_SIZE>`), producing specialized, optimized code without runtime branch overhead.
    - *Resource Management (RAII)*: Automatic cleanup (`std::unique_ptr`, `std::fstream`) eliminates memory leaks and dangling file descriptors during complex B+ tree node splits, merges, and early exits.
    - *Type-Safe Data Layout*: Direct struct memory mapping (`reinterpret_cast<char*>`, `memcpy`) provides identical hardware-level memory layout to C, without unsafe `void*` boilerplate.
  * **vs. Java / C#**:
    - *Garbage Collection*: JVM/CLR garbage collection introduces non-deterministic latency spikes during microsecond/nanosecond Task 3 benchmarks.
    - *Object Layout Overhead*: Java objects carry a 12–16 byte memory header and cannot be mapped directly into contiguous on-disk disk blocks without manual serialization (`ByteBuffer`).

---

### 2. Block Size ($B$) & Sensitivity Analysis (Ablation)

* **Decision**: Implement configurable block sizes ($B \in \{100, 200, 400, 512\}$ bytes) rather than hardcoding a single arbitrary size.
* **Rationale**:
  * *Real-World vs. Pedagogical Conflict*: Real storage drives use 4 KB (SSD pages) or 512 B (disk sectors). However, with 26,651 rows, a 4 KB block would yield a shallow 1-to-2 level B+ tree, making non-trivial multi-level tree growth, splitting, and merging untestable.
  * *First-Principles Justification*: Testing across a spectrum (100B to 512B) demonstrates how block size mathematically dictates records per block, node fanout parameter $n$, tree height, and total I/O cost.
  * *Viva Preparation*: Supports dynamic switching via CLI argument `--block-size <N>`.

---

### 3. Record Layout & Storage Optimizations

* **Decision**: Fixed-length packed record layout without slotted page indirection.
* **Rationale**:
  * *Empirical Grounding*: Analysis of all 26,651 rows in `games.txt` confirmed that **zero variable-length fields exist**. Even `GAME_DATE_EST` is strictly 10 characters (`DD/MM/YYYY`) in every single row.
  * *Slotted Page Overhead Avoided*: Slotted pages require 4 bytes per slot in the page header to track dynamic offsets and lengths. For fixed-length records, this adds unnecessary overhead.
  * *Addressing Formula*: Allows $O(1)$ arithmetic byte addressing:
    $$\text{Record Address} = \text{Block Base} + \text{Header Size} + (\text{Slot Index} \times \text{Record Size})$$
  * *Packing Scheme*:
    - `GAME_DATE_EST`: 10 bytes ASCII (or 4 bytes packed `YYYYMMDD`).
    - `TEAM_ID_home`: 4 bytes (`uint32_t`, max $1.61\text{B} < 4.29\text{B}$).
    - `PTS_home`, `AST_home`, `REB_home`: 2 bytes each (`int16_t`, covers max basketball values with `-1` sentinel for missing data).
    - `FG_PCT_home`, `FT_PCT_home`, `FG3_PCT_home`: 4 bytes each (IEEE 754 32-bit single-precision float).
    - `HOME_TEAM_WINS`: 1 byte (`uint8_t` / `bool`).
    - Total aligned size: **36 bytes** (natural 4-byte struct alignment).

---

### 4. Handling Missing Data (99 Incomplete Rows)

* **Decision**: Ingest all 26,651 rows, utilizing `-1` (integers) and `-1.0f` (floats) as sentinel values for the 99 incomplete rows from late 2003.
* **Rationale**:
  * Preserves 100% data integrity as specified in Task 1 without discarding rows.
  * Prevents floating-point parsing crashes or corrupted block offsets.
  * Sentinel values are safely ignored during `FG_PCT_home > 0.5` index queries since `-1.0 < 0.5`.

---

### 5. B+ Tree Duplicate Key Design & Ablation Study

* **Decision**: Implement an ablation comparison between:
  1. **Approach A (Standard B+ Tree)**: Duplicate keys permitted across leaf nodes.
  2. **Approach B (Inverted Bucket List)**: Unique keys in B+ tree pointing to linked bucket blocks of `RecordID`s.
* **Rationale**:
  * *Empirical Finding*: Out of 26,552 valid rows, there are **only 363 unique keys** (98.63% duplicate ratio). The key `0.500` appears 848 times.
  * *Academic & Performance Value*: Comparing Approach A vs Approach B provides a publishable-grade comparison in the report, analyzing index size, tree depth, and traversal I/O differences.

---

### 6. Deletion Mechanics: Logical Tombstones vs. Compaction

* **Decision**: Logical Deletion (Tombstone flag in block slot) + B+ tree index key removal.
* **Rationale**:
  * *Preventing Pointer Corruption*: If records are physically shifted inside a data block during deletion, the `slot_index` of all subsequent records in that block changes. Any existing `RecordID(block_id, slot_index)` stored in other indexes or references would point to corrupted/wrong records.
  * *Efficiency*: Marking `is_deleted = true` is $O(1)$ and maintains stable record addressing.

---

### 7. Evaluation & Benchmark Pipeline: 3-Phase Execution

* **Decision**: Execute Task 3 in three distinct phases:
  1. **Phase 1: Linear Scan Retrieval Benchmark** (reads clean disk, measures time and blocks).
  2. **Phase 2: B+ Tree Retrieval Benchmark** (reads clean disk, measures time, index nodes, data blocks, and computes average `FG_PCT_home`).
  3. **Phase 3: Deletion Commit** (updates tombstones in data blocks, removes keys from B+ tree, rebalances nodes, and reports updated tree metrics).
* **Rationale**:
  * If deletion is executed before or during the linear scan, the linear scan would evaluate an already modified dataset, invalidating the comparative benchmark.
  * Ensures 100% fair, identical baseline conditions for both algorithms.

---

### 8. Simulated Disk Management & I/O Accounting

* **Decision**: Implement an explicit `DiskManager` module that writes to real binary files (`data_disk.bin`, `index_disk.bin`) and tracks exact I/O operations.
* **Rationale**:
  * Fulfills the project requirement of simulating disk storage without risking host filesystem corruption.
  * Provides hardware-level I/O counters: every `read_block` and `write_block` call increments explicit counters, guaranteeing that reported statistics are measured, not estimated.
  * Includes disk snapshotting (`data_disk.backup.bin`) for rapid reset during live TA demonstration.

# SC3020 / CZ4031 Project 1: Database Storage & B+ Tree Indexing Engine

This repository contains the complete implementation of a disk-based storage component and B+ tree indexing engine designed for **SC3020 / CZ4031 Database System Principles**.

The system is implemented in **Modern C++ (C++17)** with zero external dependencies, providing deterministic byte-level disk simulation, precise block I/O access tracking, and empirical benchmarking on historical NBA game data (`games.txt`).

---

## 🚀 Quick Navigation for Collaborators & Evaluators
* 📋 **[Assignment PDF Mapping Guide](docs/ASSIGNMENT_MAPPING_GUIDE.md)**: Direct question-by-question mapping showing where each PDF requirement is implemented and the exact numbers to cite in your report.
* 📚 **[Theoretical Storage Architecture](docs/storage_organization_theory.md)**: Textbook-level rationale covering unspanned blocks, Heap file organization, and the 3 canonical field-packing cases.
* 📊 **[Experimental Results & Tables](results/EXPERIMENTAL_RESULTS.md)**: Pre-formatted tables and benchmarks ready for the 20-page report.
* 🏗️ **[Design Decisions Log](docs/design_decisions.md)**: Architectural justifications for C++, block sizing, and duplicate key handling.

---

## Table of Contents
1. [Project Overview](#project-overview)
2. [Environmental Dependencies & Prerequisites](#environmental-dependencies--prerequisites)
3. [Installation & Build Guide](#installation--build-guide)
   - [Windows (MinGW / GCC)](#option-a-windows-powershell--cmd)
   - [macOS (Clang / GCC)](#option-b-macos)
   - [Linux (Ubuntu / Debian)](#option-c-linux-ubuntu--debian)
   - [Cross-Platform CMake Build](#option-d-cross-platform-cmake)
4. [How to Use the Codebase](#how-to-use-the-codebase)
   - [Running the Default Tasks 1, 2, 3 Pipeline](#1-running-the-default-tasks-1-2-3-pipeline)
   - [Running Custom Queries for TA / Viva Demonstration](#2-running-custom-queries-for-ta--viva-demonstration)
   - [Running the Comprehensive Ablation Study](#3-running-the-comprehensive-ablation-study)
   - [Running the Data Exploration Python Scripts (Optional)](#4-running-the-data-exploration-scripts-optional)
5. [Codebase Architecture & File Structure](#codebase-architecture--file-structure)
6. [Experimental Results Summary](#experimental-results-summary)

---

## Project Overview

* **Task 1: Storage Component**
  * Fixed-length packed record layout (36 bytes, 4-byte naturally aligned).
  * On-disk block format with an 8-byte header (`num_records`, `block_id`, `slot_bitmap` for $O(1)$ tombstoning).
  * Disk simulation via real binary disk files (`.bin`) with byte-level I/O accounting.
* **Task 2: B+ Tree Indexing Component**
  * Fully on-disk B+ Tree indexing `FG_PCT_home` (float).
  * Dynamic calculation of parameter $n$ for internal nodes ($n_{\text{internal}} = 47$) and leaf nodes ($n_{\text{leaf}} = 31$).
  * Iterative insertion with recursive node splitting, parent propagation, and root elevation.
* **Task 3: Query & Deletion Benchmark**
  * 3-Phase execution pipeline ensuring a fair, uncorrupted comparison between B+ Tree retrieval and brute-force linear scan.
  * Range deletion of keys strictly above `0.5`, data block tombstoning, and B+ tree rebalancing.
* **Ablation Study**:
  * Multi-block size sensitivity analysis ($B \in \{100, 200, 400, 512\}$ bytes).
  * Duplicate-handling comparison: Standard Duplicate Keys (Approach A) vs. Inverted Bucket Lists (Approach B).

---

## Environmental Dependencies & Prerequisites

### 1. C++ Compiler (Required)
The codebase uses **standard C++17** and relies strictly on the C++ Standard Library. **No third-party C++ libraries (such as Boost) are required.**
* **Windows**: MinGW-w64 GCC (v9.0+) or Microsoft Visual C++ (MSVC 2019+).
* **macOS**: Apple Clang (Xcode Command Line Tools) or Homebrew GCC.
* **Linux**: GCC / G++ (v9.0+) or Clang (v10.0+).

### 2. Build Tool (Optional)
* **CMake 3.15+** (Optional, for standard cross-platform builds).
* Direct compilation via `g++` or `clang++` is fully supported with a single command.

### 3. Python 3 & `uv` (Optional, only for exploratory data analysis)
* Located in `data_exploration/` for generating the data dictionary and empirical profile.

---

## Installation & Build Guide

### Option A: Windows (PowerShell / CMD)

If you have MinGW-w64 installed:

```powershell
# Navigate to the project root
cd c:\Users\user\Projects\2026\sc3020-project-1

# Compile with static runtime linking (produces standalone executable)
g++ -std=c++17 -O3 -static -static-libgcc -static-libstdc++ -Iinclude src/disk_manager.cpp src/main.cpp -o sc3020_project.exe
```

### Option B: macOS

Open Terminal and run:

```bash
# Ensure Xcode command line tools are installed
xcode-select --install

# Compile using clang++
clang++ -std=c++17 -O3 -Iinclude src/disk_manager.cpp src/main.cpp -o sc3020_project
```

### Option C: Linux (Ubuntu / Debian)

Open Terminal and run:

```bash
# Install build essentials if not already installed
sudo apt-get update && sudo apt-get install -y build-essential

# Compile using g++
g++ -std=c++17 -O3 -Iinclude src/disk_manager.cpp src/main.cpp -o sc3020_project
```

### Option D: Cross-Platform CMake

If you prefer using CMake on any operating system:

```bash
# Create build directory
mkdir build && cd build

# Configure and compile
cmake ..
cmake --build . --config Release

# The binary will be created in build/ (or build/Release/ on Windows MSVC)
```

---

## How to Use the Codebase

### 1. Running the Default Tasks 1, 2, 3 Pipeline
By default, the program runs the full end-to-end pipeline with **Block Size = 400 bytes**:

```powershell
# Windows
.\sc3020_project.exe --block-size 400

# macOS / Linux
./sc3020_project --block-size 400
```

**Output provided**:
* Task 1 Storage statistics (record size, record count, records per block, total blocks).
* Task 2 B+ Tree statistics (parameter $n$, total nodes, tree height, root keys).
* Task 3 Query and deletion results (index nodes accessed, data blocks accessed, games deleted, average `FG_PCT_home`, execution time comparison against linear scan, updated B+ tree statistics).

---

### 2. Running Custom Queries for TA / Viva Demonstration
During the lab demonstration (viva), the TA may ask you to modify parameters on the fly. The executable accepts clean CLI arguments:

```powershell
# Test with Block Size = 200 bytes
.\sc3020_project.exe --block-size 200

# Test with Block Size = 512 bytes
.\sc3020_project.exe --block-size 512

# Test with a different query threshold (e.g., FG_PCT_home > 0.6)
.\sc3020_project.exe --block-size 400 --threshold 0.6

# Test on a different dataset file
.\sc3020_project.exe --dataset path/to/other_games.txt
```

To view all available options:
```powershell
.\sc3020_project.exe --help
```

---

### 3. Running the Comprehensive Ablation Study
To generate the multi-block-size sensitivity tables and the Approach A vs. Approach B comparison tables for your written report:

```powershell
.\sc3020_project.exe --ablation
```

This runs:
1. **Multi-Block Size Benchmark**: Tests $B \in \{100, 200, 400, 512\}$ bytes, reporting records per block, total data blocks, tree height, total index nodes, and linear scan vs B+ tree runtimes.
2. **Architecture Benchmark**: Compares Standard Duplicate Keys (Approach A) vs Inverted Bucket Lists (Approach B) at $B = 400\text{ bytes}$.

---

### 4. Running the Data Exploration Scripts (Optional)
If your teammates wish to re-run the Python data profiling scripts:

```powershell
# Run with uv (recommended fast runner)
uv run data_exploration/explore_data.py
uv run data_exploration/check_nulls.py

# Or run with standard Python
python data_exploration/explore_data.py
```

The resulting markdown reports are saved in:
* `data_exploration/data_analysis_report.md`
* `data_exploration/data_dictionary.md`

---

## Codebase Architecture & File Structure

```
sc3020-project-1/
├── CMakeLists.txt              # Cross-platform CMake configuration
├── README.md                   # Complete user, developer, and installation guide
├── games.txt                   # Raw NBA dataset (26,651 records, 2003-2022)
│
├── include/                    # Header files
│   ├── config.hpp              # Type definitions (block_id_t, slot_id_t), RecordID, sentinels
│   ├── record.hpp              # 36-byte packed Record struct & TSV parser
│   ├── block.hpp               # Templated on-disk Block<B> with 8-byte header & slot bitmap
│   ├── disk_manager.hpp        # Binary simulated disk manager & I/O access counters
│   ├── storage_manager.hpp     # Storage layer: loader, RID reader/deleter, linear scan
│   ├── bplus_node.hpp          # Binary on-disk node layout for internal & leaf nodes
│   ├── bplus_tree.hpp          # Approach A: Standard B+ Tree with duplicate keys
│   └── bplus_tree_bucket.hpp   # Approach B: Deduplicated B+ Tree with inverted buckets
│
├── src/                        # Implementations
│   ├── disk_manager.cpp        # File I/O operations, disk allocation, and snapshots
│   └── main.cpp                # CLI entry point, Task 1-3 runner, and ablation suite
│
├── tests/                      # Unit & integration test suites
│   ├── test_storage.cpp        # Tests for Task 1 and linear scan
│   └── test_bplus_tree.cpp     # Tests for Task 2 and B+ tree range queries
│
├── data_exploration/           # Empirical analysis & domain references
│   ├── explore_data.py         # Empirical data profiler
│   ├── check_nulls.py          # Script analyzing the 99 incomplete rows
│   ├── data_analysis_report.md # Empirical profile of games.txt
│   └── data_dictionary.md      # Full basketball domain data dictionary
│
└── docs/                       # Architectural documentation
    ├── design_decisions.md     # All 8 architectural design decisions & rationales
    └── storage_organization_theory.md # Textbook storage theory: unspanned blocks & 3 record cases
```

---

## Experimental Results Summary

### Task 1: Storage Statistics ($B = 400\text{ bytes}$)
* **Record Size**: 36 bytes (4-byte aligned).
* **Total Records**: 26,651 records.
* **Records per Block**: 10 records.
* **Total Blocks**: 2,666 blocks (~1.02 MB).

### Task 2: B+ Tree Index ($B = 400\text{ bytes}$)
* **Parameter $n$**: $n_{\text{internal}} = 47\text{ keys}$, $n_{\text{leaf}} = 31\text{ records/keys}$.
* **Total Nodes**: 1,596 on-disk blocks.
* **Tree Height**: 3 levels.
* **Root Keys**: 47 keys spanning $[0.354, 0.580]$.

### Task 3: Query & Deletion (`FG_PCT_home > 0.5`)
* **Index Nodes Accessed**: 343 nodes.
* **Data Blocks Accessed**: 2,434 blocks (unique) / 6,054 uncached accesses.
* **Games Deleted**: Exactly 6,054 games.
* **Average of Returned `FG_PCT_home`**: **0.536966**.
* **Retrieval Time**: **~3.22 ms** (B+ Tree) vs. **~22.97 ms** (Linear Scan) $\implies$ **~7.12x speedup**.

---

## Team Contributions & Declarations

* **Repository Access**: Private OneDrive / Google Drive repository.
* **Generative AI Declaration**: AI-assisted development using Google Antigravity for empirical data profiling, mathematical derivation of node sizing, and boilerplate generation. All algorithms, I/O counters, and architectural designs were independently verified against first principles.
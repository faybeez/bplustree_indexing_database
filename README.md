# SC3020 / CZ4031 Project 1: Database Storage & B+ Tree Indexing Engine

This repository contains the complete implementation of a disk-based storage component and B+ tree indexing engine designed for **SC3020 / CZ4031 Database System Principles**.

The system is implemented in **Modern C++ (C++17)** with zero external dependencies, providing deterministic byte-level disk simulation, precise block I/O access tracking, and empirical benchmarking on historical NBA game data (`games.txt`).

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
│   ├── bplus_overflow_node.hpp # Layout for overflow node 
│   ├── bplus_tree.hpp          # B+ Tree 
│
├── src/                        # Implementations
│   ├── disk_manager.cpp        # File I/O operations, disk allocation, and snapshots
│   └── main.cpp                # CLI entry point, Task 1-3 runner, and ablation suite
│
├── tests/                      # Unit & integration test suites
│   ├── test_storage.cpp        # Tests for Task 1 and linear scan
│   └── test_bplus_tree.cpp     # Tests for Task 2 and B+ tree range queries

```
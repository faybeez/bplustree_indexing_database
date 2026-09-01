# SC3020 / CZ4031: In-Person Viva & Live Coding Defense Guide

This guide prepares your group for the **live in-person examination (viva)** with the professor or Teaching Assistant (TA).

---

## 1. What to Expect in the In-Person Session

The viva session typically lasts **15 to 20 minutes** per group and follows this format:
1. **Demonstration (3-5 mins)**: Run the compiled executable and show Task 1, 2, and 3 outputs.
2. **Code Explanation (5 mins)**: Each member explains their contribution (e.g. Storage Manager, B+ Tree node splitting, 3-Phase deletion pipeline).
3. **Live Coding Task (5-7 mins)**: The TA asks you to modify the code on the spot, recompile, and run it.

---

## 2. Live Coding Scenarios & Exact Code Modifications

### Scenario A: Change the Query Condition / Operator
* **TA Question**: *"Can you change the query to find games with `FG_PCT_home < 0.40` (or between `0.45` and `0.55`)?"*
* **Where to modify**: [`include/bplus_tree.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/bplus_tree.hpp) lines 90–125.
* **Code Modification**:
  ```cpp
  // In search_strictly_greater (or duplicate to search_range):
  for (uint16_t i = 0; i < num_keys; ++i) {
      // For Less Than:
      if (keys[i] < threshold) results.push_back(rids[i]);

      // For Range [low, high]:
      // if (keys[i] >= low && keys[i] <= high) results.push_back(rids[i]);
  }
  ```
* **Compile & Run**:
  ```powershell
  g++ -std=c++17 -O3 -static -static-libgcc -static-libstdc++ -Iinclude src/disk_manager.cpp src/main.cpp -o sc3020_project.exe
  .\sc3020_project.exe --block-size 400
  ```

---

### Scenario B: Test on an Unseen / New Dataset
* **TA Question**: *"Here is a file `new_data.txt`. Run your program on it."*
* **Solution (Zero code changes needed!)**:
  * Use the `--dataset` CLI flag:
    ```powershell
    .\sc3020_project.exe --dataset new_data.txt
    ```

---

### Scenario C: Index a Different Attribute (e.g., Points `PTS_home`)
* **TA Question**: *"What if we want to build the B+ tree index on `PTS_home` instead of `FG_PCT_home`?"*
* **Where to modify**: [`include/storage_manager.hpp`](file:///c:/Users/user/Projects/2026/sc3020-project-1/include/storage_manager.hpp) line 58.
* **Code Modification**:
  ```cpp
  // Currently:
  if (rec.fg_pct_home >= 0.0f) {
      indexed_records.emplace_back(rid, rec.fg_pct_home);
  }

  // Change to PTS_home (cast to float since key_t is float):
  if (rec.pts_home >= 0) {
      indexed_records.emplace_back(rid, static_cast<float>(rec.pts_home));
  }
  ```
* **In `src/main.cpp` line 52**:
  Change threshold from `0.5f` to e.g. `100.0f` (since points are >100).
  ```powershell
  .\sc3020_project.exe --block-size 400 --threshold 100
  ```

---

### Scenario D: Change Block Size
* **TA Question**: *"Show me the tree metrics if block size is 200 bytes or 1024 bytes."*
* **Solution (Zero code changes needed!)**:
  ```powershell
  .\sc3020_project.exe --block-size 200
  .\sc3020_project.exe --block-size 1024
  ```

---

### Scenario E: Ad-Hoc Insertion of a Single Record
* **TA Question**: *"Manually insert this game: Date: 01/01/2026, Team: 1610612740, FG_PCT: 0.888. Does the tree find it?"*
* **Where to modify**: Add this snippet at the end of Task 2 in `src/main.cpp`:
  ```cpp
  Record new_game;
  std::strncpy(new_game.game_date_est, "01/01/2026", 10);
  new_game.team_id_home = 1610612740;
  new_game.fg_pct_home = 0.888f;

  slot_id_t new_slot;
  block_id_t tail_block_id = sm.get_disk_manager()->get_total_blocks() - 1;
  RecordID new_rid{tail_block_id, 0};

  // Insert into B+ Tree
  tree.insert(new_game.fg_pct_home, new_rid);
  std::cout << "[VIVA DEMO] Successfully inserted ad-hoc record with FG_PCT = 0.888!\n";
  ```

---

## 3. Likely Oral Questions & Model Answers

1. **Q: Why are your records unspanned?**
   * **A**: *"Because record size is 36 bytes, which is much smaller than our block size (400B/512B). Spanned records would require reading two disk blocks for boundary records, doubling the I/O cost. Unspanned guarantees exactly 1 I/O per record read."*
2. **Q: How does your deletion work without corrupting existing RecordIDs?**
   * **A**: *"We use a logical tombstone bit in the 8-byte block header (`slot_bitmap`). This marks the slot as deleted in $O(1)$ time without shifting subsequent records, keeping all existing `(block_id, slot_id)` pointers valid."*
3. **Q: Why is your retrieval benchmark separated from the deletion commit?**
   * **A**: *"If either linear scan or B+ tree deleted records first, the second algorithm would evaluate an already modified dataset. Our 3-phase pipeline runs both benchmarks on the clean dataset first before committing deletions."*

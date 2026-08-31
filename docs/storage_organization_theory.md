# Theoretical Storage Architecture & Organization Rationale
**Course**: SC3020 / CZ4031 — Database System Principles  
**Reference Text**: Garcia-Molina, Ullman, Widom — *Database Systems: The Complete Book* (Chapters on Physical Storage and Representation of Data Elements)

---

## Executive Summary
This document provides the formal textbook-level justification for how **Records are packed into Blocks** and how **Fields are packed into Records** in our database engine. It maps the theoretical concepts taught in SC3020 directly to our implementation choices for the NBA games dataset (`games.txt`).

---

## Part 1: Packing Records into Blocks

In database storage theory, there are three fundamental design questions when organizing records within disk blocks:

```mermaid
graph TD
    A[Block-Level Organization Decisions] --> B[1. Record Separation within Blocks]
    A --> C[2. Spanned vs. Unspanned Records]
    A --> D[3. Clustered Sequential vs. Heap File]
    
    B --> B1[Decision: Fixed-Offset Arithmetic without Delimiters]
    C --> C1[Decision: Strictly Unspanned Records]
    D --> D1[Decision: Heap File + Unclustered B+ Tree Index]
```

### 1. Separating Records Within Blocks
* **The Theoretical Options**:
  1. *Byte Delimiters*: Placing special sentinel characters (e.g. `\0` or `|`) between records.
     - *Flaw*: Requires scanning the block byte-by-byte from the beginning to find the $i$-th record ($O(N)$ access time). Also risks corruption if the delimiter byte appears inside binary data (floats/integers).
  2. *Slotted Page (Indirection Directory)*: Storing an array of offsets `[offset_0, offset_1, ...]` at the block header.
     - *Flaw*: Adds 2 to 4 bytes of pointer overhead per record slot.
  3. *Fixed-Offset Arithmetic (Our Choice)*: Because every record is identical in length ($R = 36\text{ bytes}$), record $i$ begins at a mathematically exact byte offset:
     $$\text{Byte Offset}(i) = \text{sizeof(BlockHeader)} + i \times R$$
* **Our Rationale**:
  Allows $O(1)$ instantaneous random access to any record slot in constant time without scanning delimiters or maintaining a bloated offset array.

---

### 2. Spanned vs. Unspanned Records
* **The Theoretical Options**:
  1. *Spanned Records*: A record is allowed to cross block boundaries. If a block has 20 bytes left and a record is 36 bytes, 20 bytes are written to Block $K$, and 16 bytes spill into Block $K+1$ via a continuation pointer.
     - *Drawbacks*:
       - **Double I/O Penalty**: Accessing a single record frequently requires reading **two physical disk blocks** instead of one.
       - **Pointer Complexity**: Record IDs (RIDs) become variable-length or require fragment pointers.
       - **Update Fragility**: Modifying or deleting a spanned record requires multi-block locking and synchronized writes.
  2. *Unspanned Records (Our Choice)*: Records are strictly forbidden from spanning across block boundaries. If the remaining space in a block is smaller than `sizeof(Record)`, that space is padded, and the record begins at the start of the next block.
* **Our Rationale**:
  * In our system, `sizeof(Record)` is **36 bytes**, which is strictly smaller than all evaluated block sizes ($100\text{B}, 200\text{B}, 400\text{B}, 512\text{B}$).
  * Since $R \le B$, unspanned records guarantee that **every record fetch is satisfied in exactly 1 disk I/O**.
  * Internal fragmentation per block is minimal:
    - At $B = 400\text{ B}$: Header = 8B, $10 \times 36\text{B} = 360\text{B}$, padding = 32B ($8\%$ internal fragmentation).
    - At $B = 512\text{ B}$: Header = 8B, $14 \times 36\text{B} = 504\text{B}$, padding = 0B (**$0\%$ internal fragmentation**).

---

### 3. Record Placement: Clustered (Sequential) vs. Heap File
* **The Theoretical Options**:
  1. *Sequential / Clustered File*: Records are physically sorted and stored on disk in order of the key attribute (`FG_PCT_home`).
     - *Pros*: Range scans on `FG_PCT_home > 0.5` would read strictly contiguous blocks on disk.
     - *Cons*: Inserting new records requires expensive record shifts across multiple disk blocks or creating complex overflow block chains. Deletion requires compaction.
  2. *Heap File Organization (Our Choice)*: Records are placed in blocks in order of arrival (chronological game order). The B+ Tree is built as a **Secondary / Unclustered Dense Index** over the heap file.
* **Our Rationale**:
  * In real database systems, transactions and incoming games arrive chronologically. A Heap file allows $O(1)$ append-only ingestion at the tail block.
  * The B+ tree index provides $O(\log_n N)$ search and range retrieval without incurring the catastrophic re-sorting overhead of maintaining a clustered sequential disk file on every insert.

---

## Part 2: Packing Fields into Records (The 3 Canonical Cases)

Database theory defines **three canonical paradigms** for packing attributes (fields) into a tuple/record. The choice directly dictates the complexity and size of the **Record Header**.

| Feature | Case 1: Fixed Format, Fixed Length | Case 2: Fixed Format, Variable Length | Case 3: Variable Format (Schema-Flexible) |
|---|---|---|---|
| **Field Types** | All fields have fixed byte sizes (`int`, `float`, `char[10]`) | Fixed number of columns, but some have variable lengths (`VARCHAR`) | Dynamic fields (attributes may appear or be omitted per record) |
| **Record Header Contents** | Minimal / Implicit:<br>• Optional schema pointer<br>• Deletion flag / tombstone bit | Complex Record Header:<br>• Pointer to schema<br>• Total record length<br>• Offset / length array for each variable field | Heavy Self-Describing Header:<br>• Total record length<br>• Attribute count ($M$)<br>• Per-field tag (column ID, type code, length) |
| **Field Access Time** | **$O(1)$ constant time**: direct offset calculation `*(base + offset)` | **$O(1)$ with header indirection**: read offset array in header | **$O(M)$ linear scan**: must inspect field tags to find target attribute |
| **Header Byte Overhead** | **0 to 1 byte** (or 0 if bitmask is stored at block header) | **$4 + 2 \times (\# \text{var fields})$ bytes** | **$8 + 4 \times (\# \text{fields})$ bytes** (~40–50% overhead!) |
| **Suitability for NBA Dataset** | **100% Optimal** (Matches all 9 attributes in `games.txt`) | **Wasteful** (Zero variable fields exist in the data) | **Extremely Wasteful** (Over-engineered for structured relational data) |

---

### In-Depth Analysis of Why Case 1 Was Selected

#### 1. Why Case 2 (Variable Length) is Inappropriate Here
* In Case 2, records contain variable fields (e.g., `VARCHAR(255)`). To find field $k$, the record header must store an offset table `[off_1, off_2, ...]`.
* From our empirical analysis of all 26,651 rows in `games.txt` (see [`data_exploration/data_analysis_report.md`](file:///c:/Users/user/Projects/2026/sc3020-project-1/data_exploration/data_analysis_report.md)):
  * `GAME_DATE_EST`: Fixed length 10 characters (`DD/MM/YYYY`) in **every single row**.
  * `TEAM_ID_home`: Fixed 4-byte unsigned int.
  * Box score metrics (`PTS`, `FG_PCT`, etc.): Fixed 2-byte and 4-byte numeric primitives.
* **Conclusion**: Implementing Case 2 would add 4–8 bytes of header overhead per record to solve a problem that **does not exist** in our dataset, directly decreasing the records-per-block capacity.

#### 2. Why Case 3 (Variable Format) is Inappropriate Here
* Case 3 is used for document stores (MongoDB, JSON BSON) or sparse tables where rows have different columns. Each field must be prepended with a Tag: `(Field_ID, Type_ID, Length, Value)`.
* For a 33-byte NBA record, tagging all 9 fields would add at least **18 to 27 bytes of tag overhead**, blowing up the record size from 36 bytes to >60 bytes!
* This would cut the records-per-block almost in half, nearly doubling the total disk I/Os for every scan and query.

#### 3. The Elegance of Case 1 in Our System
* By selecting **Case 1 (Fixed Format with Fixed Length)**:
  * Field offsets are compile-time constants known to the compiler.
  * Accessing `rec.fg_pct_home` compiles to a single memory dereference instruction at `base + 16`.
  * The Record Header is eliminated entirely from the record payload! Instead, deletion flags are elevated to an **8-byte Block Header bitmap** (`slot_bitmap`), leaving the record itself 100% clean, tightly packed, and naturally aligned to 4-byte boundaries.

---

## Summary for Oral Examination (Viva) & Written Report

When the examiner asks:
> *"How are records packed into blocks and fields packed into records in your DBMS?"*

You can answer with textbook authority:
1. **Records into Blocks**:
   * We employ an **unspanned record organization** because record size ($36\text{B}$) is smaller than block size ($100\text{B} - 512\text{B}$). This guarantees every record is read in exactly 1 I/O without cross-block pointer chasing.
   * Records are placed in a **Heap File** structure, using fixed-offset arithmetic ($O(1)$ slot access) rather than byte delimiters.
   * An **unclustered B+ tree index** is maintained over the heap file, providing fast $O(\log_n N)$ range queries without the high write penalty of maintaining a sorted/clustered sequential file.
2. **Fields into Records**:
   * We evaluated the three canonical field-packing paradigms and proved empirically that our dataset matches **Case 1 (Fixed Format with Fixed Length)**.
   * Case 2 (Slotted/Offset headers) and Case 3 (Tagged variable format) were rejected because they introduce 4 to 27 bytes of unnecessary header bloat per record for attributes that have strictly invariant sizes.

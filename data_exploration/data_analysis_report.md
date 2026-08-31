# NBA Games Dataset Analysis Report (First Principles)

- **Source File**: `games.txt`
- **Total Rows (excluding header)**: 26651
- **Total Columns**: 9
- **Column Count Consistency**: {9: 26651}

---

## 1. Column-by-Column Empirical Profile

| Index | Column Name | Empty/Null | Max Str Len | Inferred Type | Value Range | Recommended Byte Size | Rationale |
|---|---|---|---|---|---|---|---|
| 0 | `GAME_DATE_EST` | 0 | 10 | `uint32_t (or char[10])` | String length: 10 | **10 bytes** | Fixed format DD/MM/YYYY (10 chars) or packed date (4 bytes) |
| 1 | `TEAM_ID_home` | 0 | 10 | `uint32_t (or int64_t)` | [1610612737, 1610612766] | **4 bytes** | Max value 1610612766 fits in 4 bytes (uint32_t max 4.29B) |
| 2 | `PTS_home` | 99 | 3 | `uint8_t / uint16_t` | [36, 168] | **2 bytes** | Fits comfortably in 1-2 bytes (max 168) |
| 3 | `FG_PCT_home` | 99 | 5 | `float (IEEE 754)` | [0.2500, 0.6840] | **4 bytes** | Shooting percentages [0.0 - 1.0], 4-byte single precision float gives ~7 decimal digits |
| 4 | `FT_PCT_home` | 99 | 5 | `float (IEEE 754)` | [0.1430, 1.0000] | **4 bytes** | Shooting percentages [0.0 - 1.0], 4-byte single precision float gives ~7 decimal digits |
| 5 | `FG3_PCT_home` | 99 | 5 | `float (IEEE 754)` | [0.0000, 1.0000] | **4 bytes** | Shooting percentages [0.0 - 1.0], 4-byte single precision float gives ~7 decimal digits |
| 6 | `AST_home` | 99 | 2 | `uint8_t / uint16_t` | [6, 50] | **2 bytes** | Fits comfortably in 1-2 bytes (max 50) |
| 7 | `REB_home` | 99 | 2 | `uint8_t / uint16_t` | [15, 72] | **2 bytes** | Fits comfortably in 1-2 bytes (max 72) |
| 8 | `HOME_TEAM_WINS` | 0 | 1 | `uint8_t (bool)` | [0, 1] | **1 bytes** | Binary 0 or 1, fits in 1 byte |

**Total raw payload size per record (unaligned)**: ~33 bytes.


---

## 2. Key Attribute Analysis: `FG_PCT_home` (Crucial for B+ Tree)
- **Total Values**: 26552
- **Unique Keys**: 363 (out of 26552 records)
- **Duplicate Ratio**: 98.63% duplicate keys!
- **Most Frequent Keys**: [(0.5, 848), (0.494, 577), (0.506, 523), (0.488, 394), (0.481, 312)]

### Task 3 Ground Truth for Query (`FG_PCT_home > 0.5`):
- **Number of records strictly > 0.5**: **6054** (out of 26651, ~22.72%)
- **Expected Average of `FG_PCT_home` for returned records**: **0.536966**

---

## 3. First-Principles Implications for Database Design

1. **Data Integrity & Completeness**: Check for empty or malformed rows.
2. **Duplicate Keys in B+ Tree**: Over 98% of keys have duplicates! A single key can have 50-100+ associated game records.
   - **Design Decision**: Can leaf nodes store duplicate keys repeatedly, or should each unique key point to a list/bucket of Record IDs?
3. **Block Size & Record Packing**:
   - With a record size of e.g. ~32 - 40 bytes, how many records fit into standard block sizes (e.g. 100B, 400B, 512B, 1024B, 4096B)?
   - How does this influence tree height and I/O accesses?
# NBA Games Dataset - Data Dictionary

This data dictionary documents the empirical schema, basketball domain definitions, valid ranges, and storage sizing for the `games.txt` dataset used in **SC3020 / CZ4031 Project 1**.

The dataset originates from the official NBA historical statistics (popularized on Kaggle by Nathan Lauga), covering games from **2003 through 2022**.

---

## Attribute Specifications

| Column Name | Basketball Domain Definition | Data Format in Raw File | Empirical Value Range | Recommended C/C++ Type | Physical Storage Size | Sizing & Design Rationale |
|---|---|---|---|---|---|---|
| `GAME_DATE_EST` | Date the game took place (Eastern Standard Time) | String (`DD/MM/YYYY`) | `24/10/2003` to `22/12/2022` | `char[10]` (or `uint32_t`) | **10 bytes** (or 4 bytes) | Fixed length format: 2 digits day, 2 digits month, 4 digits year, 2 slashes. Can be stored directly as 10-char ASCII or parsed into a packed integer `YYYYMMDD`. |
| `TEAM_ID_home` | Unique NBA franchise identifier for the home team | Integer string | `1610612737` to `1610612766` | `uint32_t` | **4 bytes** | Bounded in $[1.61 \times 10^9, 1.62 \times 10^9]$. Standard 32-bit unsigned int (max $4.29 \times 10^9$) covers this comfortably without wasting space. |
| `PTS_home` | Total points scored by the home team | Integer string | `36` to `168` (or empty) | `int16_t` | **2 bytes** | Points in basketball rarely exceed 200. Fits in 2 bytes (or `int8_t` with offset). `int16_t` allows `-1` sentinel for missing data. |
| `FG_PCT_home` | **Field Goal Percentage** (Field Goals Made / Field Goals Attempted). *Primary index key for Project 1.* | Floating point string | `0.250` to `0.684` (or empty) | `float` (IEEE 754) | **4 bytes** | Standard basketball shooting percentage with 3 decimal places. 32-bit IEEE 754 float provides 6-7 significant decimal digits of precision. |
| `FT_PCT_home` | Free Throw Percentage (Free Throws Made / Free Throws Attempted) | Floating point string | `0.143` to `1.000` (or empty) | `float` (IEEE 754) | **4 bytes** | Ratio bounded $[0.0, 1.0]$. 32-bit float provides full precision. |
| `FG3_PCT_home`| Three-Point Field Goal Percentage (3PT Made / 3PT Attempted) | Floating point string | `0.000` to `1.000` (or empty) | `float` (IEEE 754) | **4 bytes** | Ratio bounded $[0.0, 1.0]$. 32-bit float provides full precision. |
| `AST_home` | Total assists recorded by the home team | Integer string | `6` to `50` (or empty) | `int16_t` | **2 bytes** | Counting metric bounded by 50 assists. Fits in `int16_t` with `-1` sentinel for missing data. |
| `REB_home` | Total rebounds recorded by the home team | Integer string | `15` to `72` (or empty) | `int16_t` | **2 bytes** | Counting metric bounded by 72 rebounds. Fits in `int16_t` with `-1` sentinel for missing data. |
| `HOME_TEAM_WINS`| Game outcome indicator (1 = Home Win, 0 = Away Win) | Binary digit string | `0` or `1` | `uint8_t` (or `bool`) | **1 byte** | Binary flag; takes 1 byte in memory/disk. |

---

## Summary of Storage Consumption

- **Raw Payload Size**:
  $$10 + 4 + 2 + 4 + 4 + 4 + 2 + 2 + 1 = \mathbf{33\text{ bytes}}$$
- **Natural 4-byte Aligned Struct Size**:
  Padding 33 bytes to a 4-byte boundary yields **36 bytes** (or **32 bytes** if `GAME_DATE_EST` is packed into a 4-byte `uint32_t`).

---

## Notable Domain Insights for Project 1

1. **Why `FG_PCT_home > 0.5` is the query in Task 3**:
   - In basketball, making more than 50% of your shots from the field (`FG_PCT > 0.5`) is the benchmark for high offensive efficiency.
   - Note on Assignment PDF: Task 3 mentions *"Delete those movies with the attribute FG_PCT_home strictly above 0.5"*. This is a minor copy-paste artifact from a prior IMDb movies assignment; the dataset is 100% NBA games.

2. **Handling the 99 Missing Rows**:
   - 99 games in late 2003 have dates and team IDs but null strings for all in-game box score stats (`PTS`, `FG_PCT`, etc.).
   - Representing missing numeric attributes with a sentinel (such as `-1` or `NaN`) allows fixed-length record layouts without file corruption.

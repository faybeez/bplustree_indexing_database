import os
import sys
import json
from collections import Counter

DATA_FILE = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "games.txt"))
OUTPUT_REPORT = os.path.abspath(os.path.join(os.path.dirname(__file__), "data_analysis_report.md"))

def analyze():
    if not os.path.exists(DATA_FILE):
        print(f"Data file not found: {DATA_FILE}")
        return

    with open(DATA_FILE, "r", encoding="utf-8") as f:
        lines = [line.rstrip("\r\n") for line in f if line.strip()]

    header_line = lines[0]
    headers = header_line.split("\t")
    raw_rows = [line.split("\t") for line in lines[1:]]

    total_records = len(raw_rows)

    # 1. Structural consistency
    col_counts = Counter(len(r) for r in raw_rows)

    # 2. Per-column inspection
    col_stats = []
    fg_pct_home_vals = []

    for i, col in enumerate(headers):
        vals = [r[i] if i < len(r) else "" for r in raw_rows]
        empty_cnt = sum(1 for v in vals if v == "")
        non_empty = [v for v in vals if v != ""]
        str_lengths = [len(v) for v in non_empty]

        # Check if numeric
        is_int = True
        is_float = True
        int_min, int_max = float("inf"), float("-inf")
        float_min, float_max = float("inf"), float("-inf")

        for v in non_empty:
            if is_int:
                try:
                    iv = int(v)
                    int_min = min(int_min, iv)
                    int_max = max(int_max, iv)
                except ValueError:
                    is_int = False

            if is_float:
                try:
                    fv = float(v)
                    float_min = min(float_min, fv)
                    float_max = max(float_max, fv)
                except ValueError:
                    is_float = False

        if col == "FG_PCT_home":
            fg_pct_home_vals = [float(v) for v in non_empty]

        col_stats.append({
            "col_name": col,
            "col_index": i,
            "empty_count": empty_cnt,
            "total_count": len(vals),
            "min_str_len": min(str_lengths) if str_lengths else 0,
            "max_str_len": max(str_lengths) if str_lengths else 0,
            "is_int": is_int,
            "int_range": (int_min, int_max) if is_int else None,
            "is_float": is_float and not is_int,
            "float_range": (float_min, float_max) if is_float and not is_int else None,
            "sample_values": non_empty[:3] if non_empty else []
        })

    # 3. FG_PCT_home specific analysis (for Task 2 & Task 3)
    fg_counter = Counter(fg_pct_home_vals)
    unique_fg_keys = len(fg_counter)
    strictly_above_05 = [x for x in fg_pct_home_vals if x > 0.5]
    above_05_count = len(strictly_above_05)
    above_05_avg = sum(strictly_above_05) / len(strictly_above_05) if strictly_above_05 else 0

    top_duplicates = fg_counter.most_common(5)

    # 4. Generate Markdown Report
    md = []
    md.append("# NBA Games Dataset Analysis Report (First Principles)")
    md.append(f"\n- **Source File**: `games.txt`")
    md.append(f"- **Total Rows (excluding header)**: {total_records}")
    md.append(f"- **Total Columns**: {len(headers)}")
    md.append(f"- **Column Count Consistency**: {dict(col_counts)}")
    md.append("\n---\n")

    md.append("## 1. Column-by-Column Empirical Profile\n")
    md.append("| Index | Column Name | Empty/Null | Max Str Len | Inferred Type | Value Range | Recommended Byte Size | Rationale |")
    md.append("|---|---|---|---|---|---|---|---|")

    total_recommended_bytes = 0

    for s in col_stats:
        col = s["col_name"]
        emp = s["empty_count"]
        max_l = s["max_str_len"]
        
        rec_type = ""
        rec_size = 0
        rationale = ""
        val_range = ""

        if col == "GAME_DATE_EST":
            val_range = f"String length: {max_l}"
            rec_type = "uint32_t (or char[10])"
            rec_size = 10
            rationale = "Fixed format DD/MM/YYYY (10 chars) or packed date (4 bytes)"
        elif col == "TEAM_ID_home":
            val_range = f"[{s['int_range'][0]}, {s['int_range'][1]}]"
            rec_type = "uint32_t (or int64_t)"
            rec_size = 4 if s['int_range'][1] <= 4294967295 else 8
            rationale = f"Max value {s['int_range'][1]} fits in 4 bytes (uint32_t max 4.29B)"
        elif col == "HOME_TEAM_WINS":
            val_range = f"[{s['int_range'][0]}, {s['int_range'][1]}]"
            rec_type = "uint8_t (bool)"
            rec_size = 1
            rationale = "Binary 0 or 1, fits in 1 byte"
        elif s["is_int"]:
            val_range = f"[{s['int_range'][0]}, {s['int_range'][1]}]"
            if s['int_range'][1] <= 255 and s['int_range'][0] >= 0:
                rec_type = "uint8_t / uint16_t"
                rec_size = 2
                rationale = f"Fits comfortably in 1-2 bytes (max {s['int_range'][1]})"
            elif s['int_range'][1] <= 65535 and s['int_range'][0] >= 0:
                rec_type = "uint16_t"
                rec_size = 2
                rationale = f"Fits in uint16_t (max {s['int_range'][1]})"
            else:
                rec_type = "int32_t"
                rec_size = 4
                rationale = f"Fits in int32_t"
        elif s["is_float"]:
            val_range = f"[{s['float_range'][0]:.4f}, {s['float_range'][1]:.4f}]"
            rec_type = "float (IEEE 754)"
            rec_size = 4
            rationale = f"Shooting percentages [0.0 - 1.0], 4-byte single precision float gives ~7 decimal digits"

        total_recommended_bytes += rec_size
        md.append(f"| {s['col_index']} | `{col}` | {emp} | {max_l} | `{rec_type}` | {val_range} | **{rec_size} bytes** | {rationale} |")

    md.append(f"\n**Total raw payload size per record (unaligned)**: ~{total_recommended_bytes} bytes.\n")
    md.append("\n---\n")

    md.append("## 2. Key Attribute Analysis: `FG_PCT_home` (Crucial for B+ Tree)")
    md.append(f"- **Total Values**: {len(fg_pct_home_vals)}")
    md.append(f"- **Unique Keys**: {unique_fg_keys} (out of {len(fg_pct_home_vals)} records)")
    md.append(f"- **Duplicate Ratio**: {(1.0 - unique_fg_keys / len(fg_pct_home_vals)) * 100:.2f}% duplicate keys!")
    md.append(f"- **Most Frequent Keys**: {top_duplicates}")
    md.append("\n### Task 3 Ground Truth for Query (`FG_PCT_home > 0.5`):")
    md.append(f"- **Number of records strictly > 0.5**: **{above_05_count}** (out of {total_records}, ~{above_05_count/total_records*100:.2f}%)")
    md.append(f"- **Expected Average of `FG_PCT_home` for returned records**: **{above_05_avg:.6f}**")
    md.append("\n---\n")

    md.append("## 3. First-Principles Implications for Database Design\n")
    md.append("1. **Data Integrity & Completeness**: Check for empty or malformed rows.")
    md.append("2. **Duplicate Keys in B+ Tree**: Over 98% of keys have duplicates! A single key can have 50-100+ associated game records.")
    md.append("   - **Design Decision**: Can leaf nodes store duplicate keys repeatedly, or should each unique key point to a list/bucket of Record IDs?")
    md.append("3. **Block Size & Record Packing**:")
    md.append("   - With a record size of e.g. ~32 - 40 bytes, how many records fit into standard block sizes (e.g. 100B, 400B, 512B, 1024B, 4096B)?")
    md.append("   - How does this influence tree height and I/O accesses?")

    report_text = "\n".join(md)

    with open(OUTPUT_REPORT, "w", encoding="utf-8") as f:
        f.write(report_text)

    print(f"Report successfully generated at: {OUTPUT_REPORT}")

if __name__ == "__main__":
    analyze()

import os

DATA_FILE = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "games.txt"))

with open(DATA_FILE, "r", encoding="utf-8") as f:
    header = f.readline().strip().split("\t")
    rows = [line.strip().split("\t") for line in f if line.strip()]

empty_rows = [r for r in rows if any(v == "" for v in r)]
print(f"Total empty rows: {len(empty_rows)}")
print(f"Sample empty row: {empty_rows[0]}")
print(f"Sample empty row dates: {[r[0] for r in empty_rows[:5]]}")

# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Parse the digitised figure tables of a Bouwhuis et al. (1985) extract.

Validation plan Task 2.4. The extract (a Markdown file kept outside the
repository, with the book's figure crops) gives each digitised figure as one
or more Markdown tables under a "### Fig. …" heading, with the reading error
in the figure's "Digitised" bullet. This writes one CSV per table, in long
form (one row per digitised value), and an index of the tables.

Each value keeps the cell exactly as printed (`raw`) next to what was read
from it:

- `approx`: the cell is marked ≈ or ~ (merged, hand-read or approximate);
- `merged`: marked * or with an "X≈Y" note (two curves within a line width);
- `gap`: — or empty, a null, or a value given only as a reference ("= CA");
- `bound`: <, ≤ or >, the value is a limit (e.g. a null below the scale);
- `lo`, `hi`: a range ("−23.4 to −25.4", "0.296–0.387"); `value` is its
  middle;
- `note`: any parenthetical remark, and "@ x" end points (`x` is then the
  end point's abscissa).

Columns the extract computed rather than read from the figure (headed
"eq. …") are kept, with `source` = `computed`.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/bouwhuis_tables.py \\
        <extract.md> <output-dir>
"""

from __future__ import annotations

import argparse
import csv
import re
import sys
from pathlib import Path

MINUS = "−"
NUMBER = r"[-+]?\d+(?:\.\d+)?"

FIELDS = ("figure", "panel", "row", "x_name", "x_unit", "x", "x_lo", "x_hi",
          "x_raw", "curve", "unit", "value", "lo", "hi", "approx", "merged",
          "gap", "bound", "source", "note", "raw")


def clean(text: str) -> str:
    return text.replace(MINUS, "-").replace("**", "").replace(" ", " ").strip()


def split_unit(header: str) -> tuple[str, str]:
    """'f (mm⁻¹)' -> ('f', 'mm⁻¹'); 'ψ₁₀ S=1/6 (/π)' -> ('ψ₁₀ S=1/6', '/π')."""
    header = clean(header)
    match = re.match(r"^(.*?)\s*\(([^()]*)\)\s*$", header)
    if match and match.group(1):
        return match.group(1).strip(), match.group(2).strip()
    return header, ""


def parse_cell(text: str) -> list[dict]:
    """Read one table cell into one or more values (cells with ' / ' hold several)."""
    raw = text.strip()
    body = clean(raw)
    if " / " in body and re.search(NUMBER, body):
        parts = [p.strip() for p in body.split(" / ")]
        values = []
        for part in parts:
            values.extend(parse_cell(part))
        for index, value in enumerate(values):
            value["sub"] = index
            value["raw"] = raw
        return values
    value = {"value": "", "lo": "", "hi": "", "approx": 0, "merged": 0, "gap": 0,
             "bound": "", "note": "", "at": "", "raw": raw, "sub": ""}
    notes = re.findall(r"\(([^()]*)\)", body)
    core = re.sub(r"\([^()]*\)", "", body).strip()
    if notes:
        value["note"] = "; ".join(n.strip() for n in notes)
    if any(re.search(r"[A-Za-z⊥∥]\s*≈\s*[A-Za-z⊥∥]", n)
           or re.search(r"merge|cross|overlap|coincide", n) for n in notes):
        value["merged"] = 1
    at = re.search(r"@\s*≈?\s*(" + NUMBER + ")", core)
    if at:
        value["at"] = at.group(1)
        core = core[:at.start()].strip()
        value["note"] = "; ".join(filter(None, [value["note"], "@ " + at.group(1)]))
    for word in ("upper", "lower", "end", "lobe", "null", "minimum", "start"):
        if re.search(rf"\b{word}\b", core):
            value["note"] = "; ".join(filter(None, [value["note"], word]))
            core = re.sub(rf"\b{word}\b", "", core).strip()
    if "≈" in core or "~" in core:
        value["approx"] = 1
    if "*" in core:
        value["merged"] = 1
    bound = re.search(r"(<|≤|>|≥)", core)
    if bound:
        value["bound"] = bound.group(1)
    if core.startswith("="):
        value["gap"] = 1
        value["note"] = "; ".join(filter(None, [value["note"], core]))
        return [value]
    numbers = re.findall(NUMBER, core.replace("…", " ").replace("–", " - "))
    # A range "a to b" or "a–b" (en dash between two numbers).
    is_range = (re.search(NUMBER + r"\s*(to|–|…)\s*≈?\s*[<≤]?\s*" + NUMBER,
                          clean(raw).replace("≈", "")) is not None) and len(numbers) >= 2
    if not numbers or core in ("—", "-", ""):
        value["gap"] = 1
        return [value]
    if is_range:
        lo, hi = float(numbers[0]), float(numbers[1])
        value["lo"], value["hi"] = f"{lo:g}", f"{hi:g}"
        value["value"] = f"{(lo + hi) / 2:g}"
    else:
        value["value"] = numbers[0]
    return [value]


def parse_key(text: str) -> dict:
    """The first column: a number, a range, '±x', 'end', or a label."""
    body = clean(text)
    key = {"x": "", "x_lo": "", "x_hi": "", "x_raw": text.strip()}
    plain = body.replace("≈", "").replace("±", "").replace("≤", "")
    numbers = re.findall(NUMBER, plain.replace("…", " ").replace("–", " - "))
    if re.fullmatch(r"\s*" + NUMBER + r"\s*(–|…)\s*" + NUMBER + r".*", plain) and len(numbers) >= 2:
        lo, hi = float(numbers[0]), float(numbers[1])
        key["x_lo"], key["x_hi"] = f"{lo:g}", f"{hi:g}"
        key["x"] = f"{(lo + hi) / 2:g}"
    elif re.match(r"^\s*" + NUMBER, plain):
        key["x"] = numbers[0]
    return key


def figure_id(heading: str) -> tuple[str, str]:
    """'### Figs. 3.22 and 3.23 — p. 118 …' -> ('3.22-3.23', '118')."""
    ids = re.findall(r"(\d+\.\d+)", heading.split("—")[0])
    page = re.search(r"p\.\s*(\d+)", heading)
    return "-".join(ids[:2]) if ids else "unknown", page.group(1) if page else ""


def panel_slug(label: str, figure: str) -> tuple[str, str]:
    """A file-name token for a panel label, and the figure it belongs to."""
    text = clean(label)
    own = re.match(r"^Fig\.\s*(\d+\.\d+)\s*(.*)$", text)
    if own:
        return "", own.group(1)
    tokens = []
    position = re.match(r"^\(([a-z]|top-left|top-right|bottom-left|bottom-right)\)", text)
    if position:
        tokens.append(position.group(1))
    side = re.match(r"^(Left|Right):", text)
    if side:
        tokens.append(side.group(1).lower())
    if "—" in text:
        after = text.split("—", 1)[1]
        word = re.sub(r"[^a-zA-Zψ]", "", after.split("(")[0]).lower()
        tokens.append("psi" if "ψ" in word else word)
    return "-".join(t for t in tokens if t), figure


def parse(extract: Path):
    lines = extract.read_text(encoding="utf-8").splitlines()
    tables = []
    figure, page, error, label = None, "", "", ""
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("### "):
            if line.startswith("### Fig"):
                figure, page = figure_id(line)
            else:
                figure = None
            error, label = "", ""
        elif line.startswith("## "):
            figure = None
        elif figure and line.lstrip().startswith("- **Digitised"):
            text = re.sub(r"^-\s*Digitised\s*", "", clean(line.strip()))
            match = re.search(r"\((.*)\)\s*:?\s*$", text)
            error = match.group(1) if match else text
        elif figure and line.startswith("|"):
            block = []
            while i < len(lines) and lines[i].startswith("|"):
                block.append(lines[i])
                i += 1
            tables.append({"figure": figure, "page": page, "error": error,
                           "label": label, "rows": block})
            label = ""
            continue
        elif figure and line.strip() and not line.lstrip().startswith(("-", "|", "  ")):
            label = line.strip()
        i += 1
    return tables


def cells(row: str) -> list[str]:
    return [c for c in row.strip().strip("|").split("|")]


def write(tables, output: Path) -> int:
    output.mkdir(parents=True, exist_ok=True)
    index_rows, used = [], {}
    for table in tables:
        header = [c.strip() for c in cells(table["rows"][0])]
        body = [cells(r) for r in table["rows"][2:]]
        slug, figure = panel_slug(table["label"], table["figure"])
        name = f"fig-{figure}" + (f"-{slug}" if slug else "")
        used[name] = used.get(name, 0) + 1
        if used[name] > 1:
            name = f"{name}-t{used[name]}"
        x_name, x_unit = split_unit(header[0])
        records = []
        for row_number, row in enumerate(body, start=1):
            key = parse_key(row[0])
            for column, cell in zip(header[1:], row[1:]):
                curve, unit = split_unit(column)
                source = "computed" if re.search(r"\beq\.", column) else "digitised"
                for value in parse_cell(cell):
                    curve_name = curve if value["sub"] == "" else f"{curve} #{value['sub'] + 1}"
                    records.append({
                        "figure": figure, "panel": table["label"], "row": row_number,
                        "x_name": x_name, "x_unit": x_unit, "x": value["at"] or key["x"],
                        "x_lo": key["x_lo"], "x_hi": key["x_hi"], "x_raw": key["x_raw"],
                        "curve": curve_name, "unit": unit, "value": value["value"],
                        "lo": value["lo"], "hi": value["hi"], "approx": value["approx"],
                        "merged": value["merged"], "gap": value["gap"], "bound": value["bound"],
                        "source": source, "note": value["note"], "raw": value["raw"]})
        with open(output / f"{name}.csv", "w", newline="", encoding="utf-8") as handle:
            writer = csv.DictWriter(handle, fieldnames=FIELDS)
            writer.writeheader()
            writer.writerows(records)
        index_rows.append({
            "file": f"{name}.csv", "figure": figure, "page": table["page"],
            "panel": table["label"], "x": f"{x_name} [{x_unit}]" if x_unit else x_name,
            "curves": "; ".join(c.strip() for c in header[1:]),
            "values": sum(1 for r in records if not r["gap"]),
            "approx": sum(r["approx"] for r in records),
            "merged": sum(r["merged"] for r in records),
            "gaps": sum(r["gap"] for r in records),
            "reading_error": table["error"]})
    with open(output / "index.csv", "w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(index_rows[0]))
        writer.writeheader()
        writer.writerows(index_rows)
    return len(index_rows)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("extract", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args(argv)
    count = write(parse(args.extract), args.output)
    print(f"{count} tables written to {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

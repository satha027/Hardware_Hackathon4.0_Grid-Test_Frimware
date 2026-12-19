"""Canonical matrix decoder and C-header generator; matrix.json owns wiring facts."""
import json
import pathlib

SOURCE = pathlib.Path(__file__).with_name("matrix.json")


def load_map():
    """Expand and validate all physical resources before returning 64 ordered entries."""
    source = json.loads(SOURCE.read_text(encoding="utf-8"))
    entries = []
    resources = set()
    assert len(source["rows"]) == 8
    for row, labels in enumerate(source["rows"], 1):
        assert len(labels) == 8
        for column, label in enumerate(labels, 1):
            direct = label[1] == "g"
            identity = int(label[0])
            board = identity if direct else 2
            signal = label[2:] if direct else label[1:]
            resource, connector_pin = source["glyph" if direct else "ports"][signal]
            key = (board, "gpio", resource) if direct else (2, "pcf", identity, resource)
            assert key not in resources, f"duplicate {key}"
            resources.add(key)
            if direct:
                assert resource not in source["reserved_gpio"][str(board)]
            else:
                assert resource != 3
            entries.append(dict(pin=(row-1)*8+column, row=row, column=column,
                coordinate=f"R{row}C{column}", label=label, board_id=board,
                gpio=resource if direct else None, expander=None if direct else identity,
                bit=None if direct else resource, addresses=[] if direct else source["addresses"][str(identity)],
                schematic_pin=connector_pin, schematic_reference=f"U{board}" if direct else f"H{identity}"))
    assert sum(e["gpio"] is not None for e in entries) == 43
    assert [sum(e["board_id"] == role and e["gpio"] is not None for e in entries) for role in (1,2,3)] == [11,16,16]
    return entries


MATRIX = load_map()


def describe(pin):
    """Return immutable-by-convention wiring metadata for one global channel."""
    if type(pin) is not int or not 1 <= pin <= 64:
        raise ValueError("pin must be 1..64")
    return dict(MATRIX[pin-1])


def generate_header():
    """Generate X-macro rows; C consumers expand independent uniqueness assertions."""
    lines = ["/* Generated from tools/matrix.json by tools/matrix_map.py; do not edit wiring here. */",
             "#ifndef MATRIX_MAP_H", "#define MATRIX_MAP_H", "#define MATRIX_ROWS(X) \\"]
    for index, e in enumerate(MATRIX):
        exp = e["expander"] or 0
        value = e["gpio"] if exp == 0 else e["bit"]
        lines.append(f' X({e["pin"]},{e["board_id"]},{exp},{value},{e["schematic_pin"]},"{e["label"]}")' + (" \\" if index != 63 else ""))
    lines += ["#endif", ""]
    return "\n".join(lines)


if __name__ == "__main__":
    root = SOURCE.parent.parent
    (root/"firmware/bsp/matrix_map.h").write_text(generate_header(), encoding="utf-8")
    (SOURCE.parent/"matrix_expanded.json").write_text(json.dumps(MATRIX, indent=2)+"\n", encoding="utf-8")

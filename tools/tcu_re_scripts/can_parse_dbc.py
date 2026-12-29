#!/usr/bin/env python3
"""can_parse_dbc.py - parse dalathegreat leaf_can_bus_messages DBC files.

Reads a DBC with a minimal, defensive parser (no external deps), prints
per-message and per-signal records with source line numbers.

Usage: python3 -I can_parse_dbc.py <file.dbc> [message_id_hex ...]
"""
import sys
import re


def parse_dbc(path):
    msgs = {}          # (can_id) -> dict(name, dlc, line, sender)
    sigs = []          # list of dicts
    comments = {}      # ("BO", id) / ("SG", id, name) -> text
    vals = {}          # (id, signame) -> "a|b desc"
    cur_msg = None
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for lineno, raw in enumerate(f, 1):
            line = raw.rstrip("\n")
            s = line.strip()
            if s.startswith("BO_ "):
                m = re.match(r"BO_ (\d+) ([A-Za-z0-9_]+)\s*:\s*(\d+)\s+(\S+)", s)
                if m:
                    cid, name, dlc, sender = int(m.group(1)), m.group(2), int(m.group(3)), m.group(4)
                    cur_msg = cid
                    msgs[cid] = {"name": name, "dlc": dlc, "line": lineno, "sender": sender}
            elif s.startswith("SG_ "):
                m = re.match(
                    r"SG_ ([A-Za-z0-9_]+)(?:\s+M)?(?:\s+m(\d+))?\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*\(([^,]+),([^)]+)\)\s*\[([^]]+)\]\s*\"([^\"]*)\"\s+(.*)",
                    s)
                if m:
                    name = m.group(1)
                    startbit = int(m.group(3))
                    length = int(m.group(4))
                    little = m.group(5) == "1"
                    signed = m.group(6) == "-"
                    scale = m.group(7).strip()
                    offset = m.group(8).strip()
                    mn, mx = m.group(9).split("|")
                    unit = m.group(10)
                    recv = m.group(11).strip()
                    muxv = m.group(2)
                    sigs.append({
                        "id": cur_msg, "name": name, "start": startbit, "len": length,
                        "intel": little, "signed": signed, "scale": scale, "offset": offset,
                        "min": mn.strip(), "max": mx.strip(), "unit": unit, "recv": recv,
                        "mux": muxv, "line": lineno,
                    })
            elif s.startswith("CM_ BO_ "):
                m = re.match(r"CM_ BO_ (\d+)\s+\"([^\"]*)\"", s)
                if m:
                    comments[("BO", int(m.group(1)))] = m.group(2)
            elif s.startswith("CM_ SG_ "):
                m = re.match(r"CM_ SG_ (\d+)\s+([A-Za-z0-9_]+)\s+\"([^\"]*)\"", s)
                if m:
                    vals_id = int(m.group(1))
                    comments[("SG", vals_id, m.group(2))] = m.group(3)
            elif s.startswith("VAL_ "):
                m = re.match(r"VAL_ (\d+)\s+([A-Za-z0-9_]+)\s+(.*)", s)
                if m:
                    vals[(int(m.group(1)), m.group(2))] = m.group(3)
    return msgs, sigs, comments, vals


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    path = sys.argv[1]
    filter_ids = set()
    for a in sys.argv[2:]:
        filter_ids.add(int(a, 0))
    msgs, sigs, comments, vals = parse_dbc(path)
    print(f"# {path}")
    for cid in sorted(msgs):
        if filter_ids and cid not in filter_ids:
            continue
        m = msgs[cid]
        cmt = comments.get(("BO", cid), "")
        print(f"\n== BO_ 0x{cid:X} {m['name']} DLC={m['dlc']} sender={m['sender']} (line {m['line']})")
        if cmt:
            print(f"   CM: {cmt}")
        for s in sigs:
            if s["id"] != cid:
                continue
            order = "Intel/LSB" if s["intel"] else "Motorola/MSB"
            v = vals.get((cid, s["name"]), "")
            c = comments.get(("SG", cid, s["name"]), "")
            mux = f" mux={s['mux']}" if s["mux"] else ""
            print(f"   SG_ {s['name']}{mux}: start={s['start']} len={s['len']} {order} "
                  f"{'signed' if s['signed'] else 'unsigned'} scale={s['scale']} off={s['offset']} "
                  f"[{s['min']}|{s['max']}] unit=\"{s['unit']}\" (line {s['line']})")
            if c:
                print(f"      CM: {c}")
            if v:
                print(f"      VAL: {v}")


if __name__ == "__main__":
    main()

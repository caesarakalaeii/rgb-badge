#!/usr/bin/env python3
"""
Print JLCPCB stock and library type (basic/extended) for every LCSC part in
design.py, and fail if any is unknown or out of stock. Needs network.

Run: python3 cad/pdb/jlc_stock.py
"""
import json
import sys
import urllib.request

import design

API = "https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList"


def lookup(lcsc):
    req = urllib.request.Request(API, json.dumps({"keyword": lcsc, "currentPage": 1, "pageSize": 5}).encode(),
                                 {"content-type": "application/json"})
    rows = json.load(urllib.request.urlopen(req, timeout=20))["data"]["componentPageInfo"]["list"] or []
    return next((r for r in rows if r["componentCode"] == lcsc), None)


def parts():
    """{LCSC: [refs]} for every real part (PWR_FLAGs carry no LCSC number)."""
    out = {}
    for p in design.PARTS:
        if "LCSC" in p.fields:
            out.setdefault(p.fields["LCSC"], []).append(p.ref)
    return out


def main():
    bad = []
    for lcsc, refs in sorted(parts().items(), key=lambda kv: kv[1][0]):
        r = lookup(lcsc)
        stock = r["stockCount"] if r else 0
        kind = r["componentLibraryType"] if r else "?"
        model = r["componentModelEn"] if r else "NOT FOUND"
        print(f"{lcsc:>10} {kind:8} {stock:>9} x{len(refs):<3} {model:32} {','.join(refs)}")
        if stock < 5 * len(refs):
            bad.append(lcsc)
    if bad:
        sys.exit(f"short or unknown: {bad}")


if __name__ == "__main__":
    main()

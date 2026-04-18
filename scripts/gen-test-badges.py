#!/usr/bin/env python3
"""
gen-test-badges.py — Parse doctest stdout and write:
  build-logs/test-results.json  — consumed by GET /api/test and the frontend health panel
  build-logs/test-badge.json    — shields.io endpoint JSON for a README badge

Usage (pipe):
  build/pc/tests/tests | python3 scripts/gen-test-badges.py

Usage (file):
  python3 scripts/gen-test-badges.py build-logs/run-tests.log
"""

import json
import re
import sys
from pathlib import Path


def parse_doctest(text):
    """Return {total, passed, failed, cases} from doctest stdout."""
    total = passed = failed = 0

    # Summary line: "[doctest] test cases:  42 |  42 passed |   0 failed |   0 skipped"
    m = re.search(
        r'test cases:\s*(\d+)\s*\|\s*(\d+)\s*passed\s*\|\s*(\d+)\s*failed',
        text,
    )
    if m:
        total  = int(m.group(1))
        passed = int(m.group(2))
        failed = int(m.group(3))

    cases = []
    # Individual case blocks:
    #   ===============================================================================
    #   <test case name>
    #   <file>:<line>
    #   PASSED  (or FAILED)
    block_re = re.compile(
        r'={3,}\n(.*?)\n[^\n]*\n(PASSED|FAILED)(?:[^\n]*\((\d+(?:\.\d+)?)\s*ms\))?',
        re.MULTILINE,
    )
    for bm in block_re.finditer(text):
        cases.append({
            'name':   bm.group(1).strip(),
            'status': bm.group(2).lower(),
            'ms':     float(bm.group(3)) if bm.group(3) else None,
        })

    # If individual cases couldn't be parsed, add a single summary entry.
    if not cases and total > 0:
        cases = [{'name': 'all tests', 'status': 'pass' if failed == 0 else 'fail', 'ms': None}]

    return {'total': total, 'passed': passed, 'failed': failed, 'cases': cases}


def shields_badge(total, failed):
    ok = failed == 0
    return {
        'schemaVersion': 1,
        'label': 'tests',
        'message': f'{total} pass' if ok else f'{failed} fail',
        'color': 'brightgreen' if ok else 'red',
    }


if __name__ == '__main__':
    if len(sys.argv) > 1:
        text = Path(sys.argv[1]).read_text()
    else:
        text = sys.stdin.read()

    out = Path('build-logs')
    out.mkdir(exist_ok=True)

    result = parse_doctest(text)
    (out / 'test-results.json').write_text(json.dumps(result, indent=2))
    (out / 'test-badge.json').write_text(
        json.dumps(shields_badge(result['total'], result['failed']), indent=2)
    )

    status = 'PASSED' if result['failed'] == 0 else 'FAILED'
    print(
        f"[gen-test-badges] {result['total']} tests, "
        f"{result['passed']} passed, {result['failed']} failed → {status}"
    )
    print('[gen-test-badges] Wrote build-logs/test-results.json and test-badge.json')
    sys.exit(1 if result['failed'] > 0 else 0)

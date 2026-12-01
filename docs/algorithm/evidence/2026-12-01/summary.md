# Member A verification

- Run 20261201-170741-All-3411d9bc
- Mode All
- Commit e780598b2eed533df28c434240e6330b18e0efbc
- Dirty checkout at start False
- Exit code 0

| Stage | Result |
|---|---|
| preflight | PASS |
| toolchain | PASS |
| qt | PASS |
| window | NOT_APPLICABLE |
| a2Build | PASS |
| a2CTest | PASS |
| artifacts | PASS |

## CTest

18 registered tests.

| Round | Pass | Fail | Skip | Not run | Exit |
|---:|---:|---:|---:|---:|---:|
| 1 | 18 | 0 | 0 | 0 | 0 |
| 2 | 18 | 0 | 0 | 0 | 0 |
| 3 | 18 | 0 | 0 | 0 | 0 |

## CSV file integrity

| Reproduced file | Records | Bytes | Records with empty cells | Empty cells |
|---|---:|---:|---:|---:|
| repeat-1/scores.csv | 219 | 69082 | 219 | 1011 |
| repeat-1/summary.csv | 31 | 5125 | 12 | 18 |
| repeat-1/comparison.csv | 219 | 34810 | 219 | 528 |
| repeat-2/scores.csv | 219 | 69082 | 219 | 1011 |
| repeat-2/summary.csv | 31 | 5125 | 12 | 18 |
| repeat-2/comparison.csv | 219 | 34810 | 219 | 528 |

Empty optional fields in the fixture are retained. Missing required fields fail validation.

| Comparison | File | Result |
|---|---|---|
| history | repeat-1/scores.csv | BYTE_IDENTICAL |
| history | repeat-1/summary.csv | BYTE_IDENTICAL |
| history | repeat-1/comparison.csv | BYTE_IDENTICAL |
| history | repeat-2/scores.csv | BYTE_IDENTICAL |
| repeats | scores.csv | BYTE_IDENTICAL |
| history | repeat-2/summary.csv | BYTE_IDENTICAL |
| repeats | summary.csv | BYTE_IDENTICAL |
| history | repeat-2/comparison.csv | BYTE_IDENTICAL |
| repeats | comparison.csv | BYTE_IDENTICAL |

[Manifest](manifest.json) | [Statistics](statistics.svg)

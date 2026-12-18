# stdc · `stdc-a1000`

NX-3 (A1000) · BSTNNX `8.3.1-de1720ad` · model `stdc`

## Test environment

| Item | Value |
|---|---|
| Board | Kalos · NX-3 (A1000) |
| System | BST OS `2.1.0_20261117-001338_371859`, kernel `5.10.59+2.0.0-rt52` |
| Runtime | libbsnnrt `0.13.0`, bstnpu `0.1.5`, firmware `master-v8.0.0`, auto engine |
| Tool | `tools/bench/bsnn_bench` (native C++17 build) |
| Method | Random input, batch 1. One untimed warm-up. Each of three rounds averages N synchronous `bsnn_run` + `bsnn_wait` calls. Report the median of the round means. Exclude input copies, explicit memory synchronization, CPU preprocessing and postprocessing. |
| Round length | A separate probe selects 50, 20, 8 or 3 calls per round at thresholds of 15, 80 and 300 ms. |
| Stability | Separate back-to-back run for at least 5 seconds after timing. |
| Date | 2026-12-18 |

## Results

| Item | Value |
|---|---|
| Timing status | Completed |
| Latency (median) | **6.053 ms** (rounds: 6.068, 6.053, 6.053 ms, 50 inferences per round) |
| Equivalent rate | **165.20 FPS** |
| Probe latency | 6.056 ms |
| NPU memory | 14.7 MiB (weights 8.0 MiB, internal 0.2 MiB, I/O 6.4 MiB) |
| Stability | 766 inferences in 5.00 s, 0 failures |
| Model UID | `0x3f53d212` |

Equivalent FPS uses the unrounded package latency. A split-model estimate sums the displayed per-package latencies once each, excluding inter-stage work and repeated calls. Stability counts use a separate wall-clock interval. This timing test does not validate output accuracy.

## Inputs and outputs

| Tensor | Shape in metadata order | Type | Layout |
|---|---|---|---|
| in 0 | 640 × 480 × 3 × 1 | UINT8 | WHD |
| out 0 | 640 × 480 × 19 × 1 | INT8 | WHD |

## Package

Directory `model/a1000/stdc-a1000/`

| File | Size (bytes) | SHA256 |
|---|---:|---|
| `stdc.ModelGraph.bin` | 80 | `051125aab2ed11a2df49c1a3bb6b4f4a4d05dec46f49a777dc690081082ad699` |
| `stdc.ModelGraph.bin.txt` | 1,193 | `a5884eb3dd4d3bfa094f3c7dda8ba98ed9ec13772555e04df0a13135a671f7af` |
| `stdc.meta` | 1,547 | `b7629232202fc4ed2057a78e9ab89aaa09f71a18e2357da9924241c3778e27a7` |
| `stdc.sdag.bin` | 9,472 | `1ee3122d763bd9110707a70a0338729ee4ac101c6fa17840cdb013ed2c4723d1` |
| `weights.bin` | 8,371,392 | `9bdc6c4ba900d98eaa8011f9fc3ddfdeb6f0e5b756324fa0b6623e8967206468` |

## Reproduce

Run in the repository root on the target board.

```bash
sh tools/bench/build.sh
sh tools/benchmark.sh model/a1000/stdc-a1000
```

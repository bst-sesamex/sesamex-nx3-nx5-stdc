English | [简体中文](./README_cn.md)

# STDC Model Evaluation

This directory documents the performance and accuracy protocols for STDC on NX-3000-D008-M / NX-5000-D016-M platforms.

## 1. Prerequisites

Use libbsnnrt 0.13.0 on NX-3000-D008-M or NX-5000-D016-M. The Python example requires Python 3, PyBSNN, NumPy and OpenCV.

## 2. Dataset

Obtain Cityscapes from the dataset publisher. Keep the original layout (`leftImg8bit/val/ + gtFine/val/`). Full datasets and batch accuracy pipelines are not included.

## 3. Board example

Run from the repository root. The example uses `munich_000000_000019_leftImg8bit.png` under `test_data/` and produces a segmentation overlay in `runtime/python/pybsnn_result.jpg`. This command checks the example only.

```bash
(cd runtime/python && python3 pybsnn_demo.py)
```

## 4. NPU inference benchmark

2026-12-18 · libbsnnrt 0.13.0 · firmware master-v8.0.0 · automatic engine selection.

| Board | System | Kernel | bstnpu driver |
|---|---|---|---|
| NX-3000-D008-M | 2.1.0_20261117-001338_371859 | 5.10.59+2.0.0-rt52 | 0.1.5 |
| NX-5000-D016-M | V2.1.1_20261210-224245_391612 | 6.1.64-rt17 | 0.2.3 |

Each package runs with random inputs and batch size 1. After one warm-up, a monotonic clock on the board measures only `bsnn_run` and `bsnn_wait`. Input copies, explicit memory synchronization and CPU pre- and post-processing are excluded. Each of three rounds averages N calls. The reported latency is the median of the three round means. Equivalent FPS is 1000 divided by latency in milliseconds.

An independent two-call probe sets N to 50 below 15 ms, 20 from 15 to under 80 ms, 8 from 80 to under 300 ms, or 3 at 300 ms and above. Single-package rates use unrounded latency. Split estimates add the reported millisecond values. A separate stability test runs for at least five seconds and counts calls by completion status. Numbered links lead to the reports. Timing does not verify accuracy.

| Model | Packages | NX-3000-D008-M (ms / FPS) | NX-5000-D016-M (ms / FPS) |
|---|---:|---:|---:|
| `stdc` | 1 | 6.053 / 165.20 ([1](../benchmarks/a1000/stdc-a1000/performance.md)) | 3.775 / 264.92 ([1](../benchmarks/c1200/stdc-c1200/performance.md)) |

### Reproduce on the board

Install g++ with C++17 support and the libbsnnrt and libbsrpc development files on the board. Start Bash at the repository root and select the target platform.

```bash
CHIP=c1200  # NX-5000-D016-M: c1200, NX-3000-D008-M: a1000
sh tools/bench/build.sh
for pkg in model/"$CHIP"/*/; do
    [ -f "$pkg/weights.bin" ] || continue
    printf "%s\n" "$pkg"
    sh tools/benchmark.sh "$pkg" || break
done
```

## 5. Accuracy Benchmark

Cityscapes semantic segmentation uses mean intersection over union (mIoU) across 19 classes. This page reports on-board inference performance. Evaluate mIoU separately on the labeled validation set.

## 6. Performance notes

Use the standalone package benchmark on this page for comparable results. The task demos, pipelined throughput and earlier measurements use separate protocols.

## 7. Previous validation results
The model has passed on-device inference verification on both NX-3000-D008-M and NX-5000-D016-M.

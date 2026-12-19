English | [简体中文](./README_cn.md)

# STDC Model Guide

Supported platforms: **NX-3000-D008-M** and **NX-5000-D016-M**.

This directory provides deployment instructions for the STDC sample, including model conversion, model packages, runtime inference, and evaluation references.

## Overview
- Task: Semantic Segmentation
- Paper: Rethinking BiSeNet For Real-time Semantic Segmentation
- Official Implementation: STDC — https://github.com/MichaelFan01/STDC-Seg

See [LICENSE](./LICENSE) for this repository’s code license. The [upstream implementation](https://github.com/MichaelFan01/STDC-Seg/blob/master/LICENSE) uses the MIT license. Check the terms for the individual weights, ONNX graphs and compiled models before use or redistribution.


## NPU inference benchmark

Each package runs with random inputs and batch size 1. After one warm-up, a monotonic clock on the board measures only `bsnn_run` and `bsnn_wait`. Input copies, explicit memory synchronization and CPU pre- and post-processing are excluded. Each of three rounds averages N calls. The reported latency is the median of the three round means. Equivalent FPS is 1000 divided by latency in milliseconds.

| Model | Packages | NX-3000-D008-M (ms / FPS) | NX-5000-D016-M (ms / FPS) |
|---|---:|---:|---:|
| `stdc` | 1 | 6.053 / 165.20 ([1](benchmarks/a1000/stdc-a1000/performance.md)) | 3.775 / 264.92 ([1](benchmarks/c1200/stdc-c1200/performance.md)) |

Numbered links lead to individual reports. See [test conditions and reproduction commands](./evaluator/README.md).

The following demo measurements are separate references. Accuracy results are from earlier evaluations. This benchmark measured performance only.

## Supported Models
| Model | Input Size | Task |
| :--- | :--- | :--- |
| stdc | 480x640 | Semantic Segmentation |

## Directory Structure
```text
.
├── conversion/                   # Model conversion instructions (reference)
├── evaluator/                    # Accuracy / performance evaluation notes
├── model/                        # Model packages and file list
├── runtime/python/               # PyBSNN Python inference
├── runtime/cpp/                  # C++ inference (source + build.sh)
└── test_data/                    # Test image and on-device output image
```

## Quick start

Copy the repository to the target board with its directory structure and executable permissions intact. Use `a1000` for NX-3000-D008-M and `c1200` for NX-5000-D016-M. The board needs libbsnnrt 0.13.0. The Python examples also require PyBSNN for the installed image, NumPy and OpenCV. Run each example separately from the repository root on the board.

### Python

```bash
(cd runtime/python && python3 pybsnn_demo.py)
```

### C++

Skip compilation when using the supplied binaries. The launcher selects the package for the detected board.

```bash
(cd runtime/cpp && bash run_demo.sh)
```

### Optional host cross-compilation

From the repository root in the SDK container supplied for the target board, choose one command for that platform.

```bash
# NX-5000-D016-M
(cd runtime/cpp && source /opt/bstos/c1200-jammy-arm64-sdk/environment-setup-sdk && bash build.sh c1200)
# NX-3000-D008-M
(cd runtime/cpp && source /opt/bstos/a1000b-jammy-arm64-sdk/environment-setup-sdk && bash build.sh a1000)
```

Deploy the resulting binary from `runtime/prebuild/` with the repository, including `model/`, `test_data/` and runtime dependencies. Run the C++ example above on the board.

See test_data/ for test input and reference output.

## Result Image Path
test_data/result.jpg is the on-device C++ semantic segmentation overlay output for the bundled test image (test_data/munich_000000_000019_leftImg8bit.png).

## Evaluation Notes
See evaluator/README.md for performance and accuracy protocols.

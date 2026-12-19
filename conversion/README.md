English | [简体中文](./README_cn.md)

# STDC Model Conversion

This document describes the conversion workflow for STDC on Black Sesame platforms. Model conversion consists of three steps: Export ONNX → Prepare Calibration Data → Quantized Compilation with bstnnx_run.

## Published Models
| Model | Input | Runtime Format |
| :--- | :--- | :--- |
| stdc | 3x480x640 | .bin model package |

## Three-Step Conversion Workflow
### Step 1: Export ONNX
Upstream implementation: STDC — https://github.com/MichaelFan01/STDC-Seg.

See [LICENSE](../LICENSE) for this repository’s code license. The [upstream implementation](https://github.com/MichaelFan01/STDC-Seg/blob/master/LICENSE) uses the MIT license. Check the terms for the individual weights, ONNX graphs and compiled models before use or redistribution.

See the [asset list](./ASSETS.md) for local file names and SHA-256 digests.
After exporting, verify the ONNX input shape, tensor name, color order, and preprocessing against the training code.
Check `model_path` in the target YAML against the files under [assets/](./assets/).
### Step 2: Prepare Calibration Data
Prepare the calibration image folder specified by `input_data_set_path` in the YAML configuration (`./calibrate_data/stdc`). `image_process_config` defines the RGB preprocessing parameters (mean / scale) used during calibration.
### Step 3: Quantized Compilation with bstnnx_run
Use the BSTNNX 8.3.1 example configuration. The ONNX model is located in assets/stdc/; create `calibrate_data/stdc/` and populate it with representative images, then run from the repository root:
```shell
cd conversion
# NX-3000-D008-M
bstnnx_run --config configs/a1000/stdc_a1000.yaml
# NX-5000-D016-M
bstnnx_run --config configs/c1200/stdc_c1200.yaml
```

## Output Protocol
Refer to the actual parsing implementation in runtime/python/pybsnn_demo.py and runtime/cpp/src/.

## Conversion Environment
The bstnnx_run compilation toolchain runs inside an x86 Docker container and is not distributed with this repository. Please obtain the corresponding toolchain package through official channels.

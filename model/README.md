English | [简体中文](./README_cn.md)

# STDC Model Files

See [current performance](../README.md) and [the per-package protocol](../evaluator/README.md). The following demo measurements are separate references. Accuracy results are from earlier evaluations. This benchmark measured performance only.

Both platform packages are recompiled with BSTNNX 8.3.1 from the repository's bundled float ONNX model (conversion/assets/stdc/stdc_480x640.onnx), so the NX-3000-D008-M and NX-5000-D016-M packages share the same graph topology and output definitions.
- stdc-a1000: stdc.ModelGraph.bin, stdc.ModelGraph.bin.txt, stdc.meta, stdc.sdag.bin, weights.bin
- stdc-c1200: same five-file layout as a1000

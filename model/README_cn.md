[English](./README.md) | 简体中文

# STDC 模型文件

本版 [统一测速结果](../README_cn.md) 与 [分包计时方法](../evaluator/README_cn.md) 使用同一测试流程。以下运行示例和历史测量仅作单独参考。精度数据沿用此前的评测结果，本轮仅测试性能。

两平台的模型包均以本仓库自带的浮点 ONNX (conversion/assets/stdc/stdc_480x640.onnx) 经 BSTNNX 8.3.1 重新编译, 因此 NX-3000-D008-M 和 NX-5000-D016-M 两包共享同一图拓扑与输出定义。
- stdc-a1000：stdc.ModelGraph.bin, stdc.ModelGraph.bin.txt, stdc.meta, stdc.sdag.bin, weights.bin
- stdc-c1200：与 a1000 相同的五文件布局

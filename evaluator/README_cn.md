[English](./README.md) | 简体中文

# STDC 模型评测

本目录记录 STDC 在 NX-3000-D008-M / NX-5000-D016-M 平台上的性能与精度口径。

## 1. 评测准备

在 NX-3000-D008-M 或 NX-5000-D016-M 上安装 libbsnnrt 0.13.0。Python 示例需要 Python 3、PyBSNN、NumPy 和 OpenCV。

## 2. 数据集

从数据集发布方获取 Cityscapes，保留官方目录结构（`leftImg8bit/val/ + gtFine/val/`）。完整数据集和批量精度评测流程未随仓库发布。

## 3. 板端示例

从仓库根目录运行。输入位于 `test_data/`，本例使用 `munich_000000_000019_leftImg8bit.png`，预期得到分割叠加图 `runtime/python/pybsnn_result.jpg`。此命令仅验证示例流程。

```bash
(cd runtime/python && python3 pybsnn_demo.py)
```

## 4. NPU 推理基准

2026-12-18 · libbsnnrt 0.13.0 · 固件 master-v8.0.0 · 自动选核。

| 板卡 | 系统 | 内核 | bstnpu 驱动 |
|---|---|---|---|
| NX-3000-D008-M | 2.1.0_20261117-001338_371859 | 5.10.59+2.0.0-rt52 | 0.1.5 |
| NX-5000-D016-M | V2.1.1_20261210-224245_391612 | 6.1.64-rt17 | 0.2.3 |

每个模型包使用随机输入，batch 为 1。首次预热后，在板端用单调时钟仅测量 `bsnn_run` 和 `bsnn_wait`，不计输入复制、显式内存同步及 CPU 前后处理。每轮执行 N 次并计算平均时延，取 3 轮平均时延的中位数。折算 FPS 为 1000 除以时延（毫秒）。

先独立探测两次调用的平均时延。低于 15 ms、15 至不足 80 ms、80 至不足 300 ms、300 ms 及以上分别使用 50、20、8、3 次。单包折算速率由工具使用未舍入时延计算。多包使用各段报告中的毫秒值相加。稳定性测试另行连续运行至少 5 秒，按执行状态统计调用次数。数字链接指向逐包报告。本次测试不验证精度。

| 模型 | 包数 | NX-3000-D008-M (ms / FPS) | NX-5000-D016-M (ms / FPS) |
|---|---:|---:|---:|
| `stdc` | 1 | 6.053 / 165.20 ([1](../benchmarks/a1000/stdc-a1000/performance.md)) | 3.775 / 264.92 ([1](../benchmarks/c1200/stdc-c1200/performance.md)) |

### 复测步骤

在目标板安装 g++（C++17）、libbsnnrt 和 libbsrpc 开发文件。从仓库根目录在 Bash 中执行，按板卡选择一个平台。

```bash
CHIP=c1200  # NX-5000-D016-M: c1200, NX-3000-D008-M: a1000
sh tools/bench/build.sh
for pkg in model/"$CHIP"/*/; do
    [ -f "$pkg/weights.bin" ] || continue
    printf "%s\n" "$pkg"
    sh tools/benchmark.sh "$pkg" || break
done
```

## 5. 精度评测

Cityscapes 语义分割采用 19 类平均交并比（mIoU）。本页报告板端推理性能，mIoU 需使用带标注的验证集单独评测。

## 6. 性能测试说明

统一测速使用本页的独立模型包测试命令。下游推理示例、流水线吞吐和历史数据分别记录。

## 7. 历史验证记录
模型已通过 NX-3000-D008-M 和 NX-5000-D016-M 板端推理验证。

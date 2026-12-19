[English](./README.md) | 简体中文

# STDC 模型转换

本文件记录 STDC 在 Black Sesame 平台上的转换说明。模型转换分三步: 导出 ONNX → 生成校准数据 → bstnnx_run 量化编译。

## 已发布模型
| 模型 | 输入 | 运行格式 |
| :--- | :--- | :--- |
| stdc | 3x480x640 | .bin 模型包 |

## 三步转换流程
### 第 1 步: 导出 ONNX
上游实现: STDC —— https://github.com/MichaelFan01/STDC-Seg。

本仓库的代码许可见 [LICENSE](../LICENSE)。[上游实现](https://github.com/MichaelFan01/STDC-Seg/blob/master/LICENSE)采用 MIT 许可。该说明针对源代码，权重、ONNX 和编译模型的使用与再分发取决于对应资产的授权。

本目录的转换资产及 SHA-256 见 [文件清单](./ASSETS.md)。
导出后请依据训练代码核对 ONNX 的输入形状、名称、颜色顺序和预处理。
使用 [assets/](./assets/) 中的文件时，请按目标 YAML 核对 `model_path`。
### 第 2 步: 准备校准数据
按 YAML 中的 `input_data_set_path` 准备校准图片目录 (`./calibrate_data/stdc`)。`image_process_config` 定义校准时的 RGB 预处理参数 (mean / scale)。
### 第 3 步: bstnnx_run 量化编译
使用 BSTNNX 8.3.1 示例配置。ONNX 已放在 assets/stdc/；请自行创建 calibrate_data/stdc/ 并放入相关图片文件, 从仓库根目录执行:
```shell
cd conversion
# NX-3000-D008-M
bstnnx_run --config configs/a1000/stdc_a1000.yaml
# NX-5000-D016-M
bstnnx_run --config configs/c1200/stdc_c1200.yaml
```

## 输出协议
以 runtime/python/pybsnn_demo.py 与 runtime/cpp/src/ 实际解析为准。

## 转换环境
bstnnx_run 编译工具链在 x86 Docker 中运行, 不随本仓库发布, 请从官方渠道获取对应版本工具链包。

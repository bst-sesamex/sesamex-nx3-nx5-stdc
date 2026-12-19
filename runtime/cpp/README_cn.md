[English](./README.md) | 简体中文

# STDC 交叉编译和板端部署

主机编译请使用目标平台配套的 SDK 容器。以下各平台示例独立执行。在新终端中从仓库根目录开始，按目标平台加载一个 SDK 环境。

## SDK 交叉编译
在对应平台的 SDK Docker 容器内执行交叉编译。
- NX-3000-D008-M
使用 `A1000 SDK` 容器：
```bash
cd runtime/cpp
source /opt/bstos/a1000b-jammy-arm64-sdk/environment-setup-sdk
./build.sh a1000
```
- NX-5000-D016-M
使用 `C1200 SDK` 容器：
```bash
cd runtime/cpp
source /opt/bstos/c1200-jammy-arm64-sdk/environment-setup-sdk
./build.sh c1200
```

`build.sh` 支持 `a1000`/`-A1000` 或 `c1200`/`-C1200` 参数，构建产物为 `build-<平台>/stdc`，并自动复制到 `../prebuild/stdc-<平台>` 供部署。

编译产物包括：

| 文件 | 说明 |
|------|------|
| `../prebuild/stdc-a1000` | AArch64 ELF 可执行文件，供 NX-3000-D008-M 板端运行 |
| `../prebuild/stdc-c1200` | AArch64 ELF 可执行文件，供 NX-5000-D016-M 板端运行 |

> 切换 runtime 版本后必须重新编译，头文件与板端 runtime 版本必须一致（默认链接 `libbsnnrt.so.0`）。

## 板端运行

在板端进入 `runtime/cpp` 目录执行：

```bash
# 自动检测平台并运行默认测试图，输出保存至 output/result.jpg 和 output/result_mask.jpg
./run_demo.sh

# 指定平台运行
./run_demo.sh c1200
./run_demo.sh -C1200
./run_demo.sh a1000
```

也可直接调用二进制指定自定义输入：

```bash
../prebuild/stdc-c1200 \
  -m ../../model/c1200/stdc-c1200/stdc.meta \
  -img ../../test_data/munich_000000_000019_leftImg8bit.png \
  -o ./output/result.jpg
```

命令行参数包括：

| 参数 | 说明 |
|------|------|
| `-m <model_path>` | `.meta` 文件路径或包含唯一 `.meta` 的目录 |
| `-img <image_file>` | 单张输入图像路径 |
| `-i <video_file>` | 输入视频文件路径 |
| `-bin <bin_file>` | 原始 UINT8 RGB CHW 二进制输入 |
| `-cam` | 摄像头输入模式（默认） |
| `-o <output_path>` | 输出图片或视频路径（保存叠加图与 `_mask` 掩码图，不弹窗） |

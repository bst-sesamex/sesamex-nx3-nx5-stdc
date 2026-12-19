English | [简体中文](./README_cn.md)

# STDC Cross-Compilation and On-Device Deployment

Use the SDK container supplied for the target platform. Run platform examples separately, starting in a fresh shell at the repository root and loading only the target SDK environment.

## SDK Cross-Compilation
Cross-compile inside the SDK Docker container for the target platform.
- NX-3000-D008-M
Use the `A1000 SDK` container:
```bash
cd runtime/cpp
source /opt/bstos/a1000b-jammy-arm64-sdk/environment-setup-sdk
./build.sh a1000
```
- NX-5000-D016-M
Use the `C1200 SDK` container:
```bash
cd runtime/cpp
source /opt/bstos/c1200-jammy-arm64-sdk/environment-setup-sdk
./build.sh c1200
```

`build.sh` accepts `a1000`/`-A1000` or `c1200`/`-C1200`, builds `build-<platform>/stdc`, and automatically copies it to `../prebuild/stdc-<platform>` for deployment.

Build artifacts include:

| File | Description |
|------|-------------|
| `../prebuild/stdc-a1000` | AArch64 ELF executable for running on NX-3000-D008-M boards |
| `../prebuild/stdc-c1200` | AArch64 ELF executable for running on NX-5000-D016-M boards |

> Always rebuild after switching runtime versions; headers must match the on-board runtime version (`libbsnnrt.so.0` by default).

## On-Device Execution

On the target board, run from `runtime/cpp`:

```bash
# Auto-detect platform and run on the bundled test image (saves output/result.jpg & output/result_mask.jpg)
./run_demo.sh

# Explicitly specify platform
./run_demo.sh c1200
./run_demo.sh -C1200
./run_demo.sh a1000
```

Or invoke the binary directly with custom inputs:

```bash
../prebuild/stdc-c1200 \
  -m ../../model/c1200/stdc-c1200/stdc.meta \
  -img ../../test_data/munich_000000_000019_leftImg8bit.png \
  -o ./output/result.jpg
```

Command-line arguments include:

| Option | Description |
|--------|-------------|
| `-m <model_path>` | Path to `.meta` file or directory containing a single `.meta` |
| `-img <image_file>` | Single input image path |
| `-i <video_file>` | Input video file path |
| `-bin <bin_file>` | Raw UINT8 RGB CHW binary input |
| `-cam` | Camera input mode (default) |
| `-o <output_path>` | Output image or video path (saves overlay and `_mask` image without GUI display) |

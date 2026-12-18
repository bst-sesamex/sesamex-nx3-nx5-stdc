import argparse
import os
import sys
import time

import cv2
import numpy as np
from pybsnn import BSNNLite

CITYSCAPES_CLASSES = (
    "road",
    "sidewalk",
    "building",
    "wall",
    "fence",
    "pole",
    "traffic light",
    "traffic sign",
    "vegetation",
    "terrain",
    "sky",
    "person",
    "rider",
    "car",
    "truck",
    "bus",
    "train",
    "motorcycle",
    "bicycle",
)

# Standard Cityscapes 19-class palette in BGR order for OpenCV visualization.
CITYSCAPES_PALETTE_BGR = np.array(
    [
        [128, 64, 128],    # 0: road
        [232, 35, 244],    # 1: sidewalk
        [70, 70, 70],      # 2: building
        [156, 102, 102],   # 3: wall
        [153, 153, 190],   # 4: fence
        [153, 153, 153],   # 5: pole
        [30, 170, 250],    # 6: traffic light
        [0, 220, 220],     # 7: traffic sign
        [35, 142, 107],    # 8: vegetation
        [152, 251, 152],   # 9: terrain
        [180, 130, 70],    # 10: sky
        [60, 20, 220],     # 11: person
        [0, 0, 255],       # 12: rider
        [142, 0, 0],       # 13: car
        [70, 0, 0],        # 14: truck
        [100, 60, 0],      # 15: bus
        [100, 80, 0],      # 16: train
        [230, 0, 0],       # 17: motorcycle
        [32, 11, 119],     # 18: bicycle
    ],
    dtype=np.uint8,
)


class STDCDemo:
    def __init__(self, model_path, input_size=(640, 480)):
        self.model = BSNNLite(model_path)
        self.input_size = input_size  # (W, H)
        self.can_raw_argmax = False
        if hasattr(self.model, "get_output_info"):
            info = self.model.get_output_info()[0]
            if not info.get("per_channel", False) and float(info.get("scale", 0.0)) > 0.0:
                self.can_raw_argmax = True

    def preprocess(self, img_bgr):
        """Aspect-preserving resize + center crop to (W, H), then RGB CHW uint8.

        Mirrors preprocess_stdc + BGR2RGB + HWC2CHW in runtime/cpp/src/main.cpp.
        Normalization (mean/scale) is folded into the compiled BSNN model.
        """
        orig_h, orig_w = img_bgr.shape[:2]
        target_w, target_h = self.input_size

        scale = max(float(target_w) / float(orig_w), float(target_h) / float(orig_h))
        new_w = int(orig_w * scale)
        new_h = int(orig_h * scale)
        resized = cv2.resize(img_bgr, (new_w, new_h), interpolation=cv2.INTER_LINEAR)

        left = max(0, (new_w - target_w) // 2)
        top = max(0, (new_h - target_h) // 2)
        right = min(new_w, left + target_w)
        bottom = min(new_h, top + target_h)
        cropped = resized[top:bottom, left:right]

        if cropped.shape[1] != target_w or cropped.shape[0] != target_h:
            pad_left = (target_w - cropped.shape[1]) // 2
            pad_right = target_w - cropped.shape[1] - pad_left
            pad_top = (target_h - cropped.shape[0]) // 2
            pad_bottom = target_h - cropped.shape[0] - pad_top
            cropped = cv2.copyMakeBorder(
                cropped,
                pad_top,
                pad_bottom,
                pad_left,
                pad_right,
                cv2.BORDER_CONSTANT,
                value=(0, 0, 0),
            )
        if cropped.shape[1] != target_w or cropped.shape[0] != target_h:
            cropped = cv2.resize(cropped, (target_w, target_h), interpolation=cv2.INTER_LINEAR)

        img_rgb = cv2.cvtColor(cropped, cv2.COLOR_BGR2RGB)
        chw = np.ascontiguousarray(img_rgb.transpose(2, 0, 1), dtype=np.uint8)
        return chw, cropped

    def postprocess(self, raw_output):
        """Convert BSNNLite output logits to a (H, W) uint8 class-index mask."""
        arr = np.asarray(raw_output)
        while arr.ndim > 3 and arr.shape[0] == 1:
            arr = arr[0]
        if arr.ndim != 3:
            raise ValueError(f"Unexpected STDC output ndim={arr.ndim}, shape={arr.shape}")

        target_w, target_h = self.input_size
        if arr.shape == (19, target_h, target_w):
            cls_map = np.argmax(arr, axis=0)
        elif arr.shape == (target_h, target_w, 19):
            cls_map = np.argmax(arr, axis=2)
        elif arr.shape == (19, target_w, target_h):
            cls_map = np.argmax(arr, axis=0).T
        elif arr.shape[0] <= 32:
            cls_map = np.argmax(arr, axis=0)
        else:
            cls_map = np.argmax(arr, axis=-1)
        return cls_map.astype(np.uint8)

    @staticmethod
    def colorize(cls_map):
        clipped = np.clip(cls_map, 0, len(CITYSCAPES_PALETTE_BGR) - 1)
        return CITYSCAPES_PALETTE_BGR[clipped]

    @staticmethod
    def make_overlay(input_bgr, colored_mask, alpha=0.5):
        if colored_mask.shape[:2] != input_bgr.shape[:2]:
            colored_mask = cv2.resize(
                colored_mask,
                (input_bgr.shape[1], input_bgr.shape[0]),
                interpolation=cv2.INTER_NEAREST,
            )
        return cv2.addWeighted(input_bgr, 1.0 - alpha, colored_mask, alpha, 0.0)

    def run(self, image_path):
        img_bgr = cv2.imread(image_path, cv2.IMREAD_COLOR)
        if img_bgr is None:
            raise FileNotFoundError(f"Failed to read image: {image_path}")

        tensor, cropped_bgr = self.preprocess(img_bgr)
        # Warmup once, then measure inference latency.
        if self.can_raw_argmax:
            _ = self.model.inference([tensor], dequant=False)
            t0 = time.perf_counter()
            raw_outputs = self.model.inference([tensor], dequant=False)
        else:
            _ = self.model.inference([tensor])
            t0 = time.perf_counter()
            raw_outputs = self.model.inference([tensor])
        infer_ms = (time.perf_counter() - t0) * 1000.0
        print(f"-> bsnn model inference time : {infer_ms:.3f} ms")

        cls_map = self.postprocess(raw_outputs[0])
        colored_mask = self.colorize(cls_map)
        overlay = self.make_overlay(cropped_bgr, colored_mask, alpha=0.5)
        return cls_map, colored_mask, overlay, raw_outputs[0].shape


def main():
    base_dir = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(
        0, os.path.normpath(os.path.join(base_dir, "../../../../../utils/py_utils/deploy"))
    )
    from pybsnn_paths import resolve_model_dir, resolve_prebuild_asset

    default_model = resolve_model_dir(base_dir, "stdc")
    default_image = resolve_prebuild_asset(base_dir, "munich_000000_000019_leftImg8bit.png")

    parser = argparse.ArgumentParser(description="STDC PyBSNN semantic segmentation demo")
    parser.add_argument("--model", default=default_model, help="Path to BSNN model directory")
    parser.add_argument("--image", default=default_image, help="Path to input image")
    parser.add_argument("--output", default="pybsnn_result.jpg", help="Output overlay image path")
    parser.add_argument("--mask-output", default="", help="Optional colored mask output path")
    args = parser.parse_args()

    print("Running STDC Demo...")
    print(f"Model : {args.model}")
    print(f"Image : {args.image}")

    demo = STDCDemo(args.model, input_size=(640, 480))
    cls_map, colored_mask, overlay, raw_shape = demo.run(args.image)

    if not cv2.imwrite(args.output, overlay):
        print(f"Error: failed to save overlay to {args.output}", file=sys.stderr)
        sys.exit(1)
    if args.mask_output:
        if not cv2.imwrite(args.mask_output, colored_mask):
            print(f"Error: failed to save mask to {args.mask_output}", file=sys.stderr)
            sys.exit(1)

    unique, counts = np.unique(cls_map, return_counts=True)
    total = cls_map.size
    top = sorted(zip(unique.tolist(), counts.tolist()), key=lambda kv: -kv[1])[:6]
    top_str = ", ".join(
        f"{CITYSCAPES_CLASSES[c] if c < len(CITYSCAPES_CLASSES) else c}({cnt * 100.0 / total:.1f}%)"
        for c, cnt in top
    )
    print(f"Output tensor shape: {raw_shape}, mask shape: {cls_map.shape}")
    print(f"Top classes: {top_str}")
    print(f"Saved result to {args.output}")
    print("Test Passed: Semantic segmentation completed successfully.")
    sys.exit(0)


if __name__ == "__main__":
    main()

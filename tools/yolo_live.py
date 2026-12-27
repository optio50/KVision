#!/usr/bin/env python3
"""One JPEG at a time through YOLO26n on an AMD or NVIDIA Vulkan device.

Each stdin line is {"path": "/path/to.jpg"}.
Each stdout line is {"ok": true, "detections": [{"label", "confidence", "x", "y", "w", "h"}]}
with x, y, w, h in 0..1 of that JPEG, or {"ok": false, "error": "..."}.

The first line is {"ok": true, "ready": true, "device": "..."} after the card is ready.
A discrete AMD card is used when one is present. Otherwise a discrete NVIDIA card is used.
A software renderer and any other vendor, including Intel, are refused.
The score floor starts at 0.20. A request can raise it. It cannot go under 0.20.
The camera is not changed.
"""

import json
import os
import sys

SIZE = 640


def score_floor(value):
    try:
        floor = float(value)
    except (TypeError, ValueError):
        return 0.20
    if floor < 0.20:
        return 0.20
    if floor > 0.90:
        return 0.90
    return floor
NAMES = (
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck", "boat", "traffic light",
    "fire hydrant", "stop sign", "parking meter", "bench", "bird", "cat", "dog", "horse", "sheep", "cow",
    "elephant", "bear", "zebra", "giraffe", "backpack", "umbrella", "handbag", "tie", "suitcase", "frisbee",
    "skis", "snowboard", "sports ball", "kite", "baseball bat", "baseball glove", "skateboard", "surfboard",
    "tennis racket", "bottle", "wine glass", "cup", "fork", "knife", "spoon", "bowl", "banana", "apple",
    "sandwich", "orange", "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair", "couch",
    "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse", "remote", "keyboard",
    "cell phone", "microwave", "oven", "toaster", "sink", "refrigerator", "book", "clock", "vase",
    "scissors", "teddy bear", "hair drier", "toothbrush",
)


def say(obj):
    sys.stdout.write(json.dumps(obj) + "\n")
    sys.stdout.flush()


def model_files():
    root = os.environ.get("YOLO_LIVE_HOME") or os.path.expanduser("~/.local/share/kvision/yolo-live")
    folder = os.path.join(root, "models")
    return os.path.join(folder, "yolo26n.ncnn.param"), os.path.join(folder, "yolo26n.ncnn.bin")


def graph_names(param_text):
    input_blob = "in0"
    box_blob = "417"
    score_blob = "418"
    for line in param_text.splitlines():
        parts = line.split()
        if len(parts) < 5:
            continue
        kind = parts[0]
        bottom = int(parts[2])
        top = int(parts[3])
        blobs = parts[4:4 + bottom + top]
        if kind == "Input" and blobs:
            input_blob = blobs[-1]
        if kind == "Slice" and "4,80" in line and top >= 2 and len(blobs) >= bottom + 2:
            box_blob = blobs[bottom]
            score_blob = blobs[bottom + 1]
    return input_blob, box_blob, score_blob


# PCI vendors. Kind 0 is a discrete card. Kind 2 is virtual and kind 3 is a CPU device.
AMD_VENDOR = 0x1002
NVIDIA_VENDOR = 0x10DE


def graphics_rank(name, vendor, kind):
    low = (name or "").lower()
    if "llvmpipe" in low or "swiftshader" in low or "lavapipe" in low:
        return None
    try:
        vendor = int(vendor)
    except (TypeError, ValueError):
        return None
    try:
        kind = int(kind) if kind is not None else None
    except (TypeError, ValueError):
        kind = None
    if kind in (2, 3):
        return None
    discrete = kind == 0
    if vendor == AMD_VENDOR:
        return 0 if discrete else 2
    if vendor == NVIDIA_VENDOR:
        return 1 if discrete else 3
    return None


def choose_graphics(devices):
    """Pick one device from (index, name, vendor, kind) rows.

    A discrete AMD card wins, then a discrete NVIDIA card, then any other AMD
    card, then any other NVIDIA card. The first row of that rank is kept.
    """
    best = None
    best_rank = None
    for index, name, vendor, kind in devices:
        rank = graphics_rank(name, vendor, kind)
        if rank is None:
            continue
        if best_rank is None or rank < best_rank:
            best = (index, str(name))
            best_rank = rank
    if best is None:
        return None, ""
    return best


def device_rows(ncnn):
    rows = []
    for index in range(ncnn.get_gpu_count()):
        info = ncnn.get_gpu_info(index)
        kind = None
        if hasattr(info, "type"):
            try:
                kind = int(info.type())
            except (TypeError, ValueError):
                kind = None
        rows.append((index, str(info.device_name()), int(info.vendor_id()), kind))
    return rows


def quiet_call(fn):
    """Hide ncnn's graphics-card list. The chosen card is reported on the ready line."""
    import os

    sys.stdout.flush()
    sys.stderr.flush()
    null = os.open(os.devnull, os.O_WRONLY)
    saved_out = os.dup(1)
    saved_err = os.dup(2)
    try:
        os.dup2(null, 1)
        os.dup2(null, 2)
        return fn()
    finally:
        sys.stdout.flush()
        sys.stderr.flush()
        os.dup2(saved_out, 1)
        os.dup2(saved_err, 2)
        os.close(saved_out)
        os.close(saved_err)
        os.close(null)


def pick_graphics(ncnn):
    def scan():
        ncnn.create_gpu_instance()
        return device_rows(ncnn)

    return choose_graphics(quiet_call(scan))


def check_graphics_choice():
    amd = "AMD Radeon"
    nvidia = "NVIDIA GeForce"
    intel = "Intel Arc"
    rows = [
        (0, intel, 0x8086, 1),
        (1, "llvmpipe", AMD_VENDOR, 3),
        (2, nvidia, NVIDIA_VENDOR, 0),
    ]
    index, name = choose_graphics(rows)
    if index != 2 or name != nvidia:
        raise SystemExit("nvidia-only")
    rows.append((3, amd, AMD_VENDOR, 0))
    index, name = choose_graphics(rows)
    if index != 3 or name != amd:
        raise SystemExit("amd-discrete-wins")
    index, name = choose_graphics([
        (0, amd, AMD_VENDOR, 1),
        (1, nvidia, NVIDIA_VENDOR, 0),
    ])
    if index != 1 or name != nvidia:
        raise SystemExit("nvidia-discrete-over-amd-integrated")
    index, name = choose_graphics([
        (0, "AMD integrated", AMD_VENDOR, 1),
        (1, intel, 0x8086, 0),
    ])
    if index != 0:
        raise SystemExit("amd-integrated")
    index, name = choose_graphics([
        (0, "llvmpipe", 0x10005, 3),
        (1, intel, 0x8086, 1),
        (2, nvidia, NVIDIA_VENDOR, 2),
    ])
    if index is not None or name != "":
        raise SystemExit("nothing-usable")
    if graphics_rank("llvmpipe (LLVM)", AMD_VENDOR, 0) is not None:
        raise SystemExit("software-name")


def prepare(path):
    import numpy as np
    from PIL import Image

    image = Image.open(path).convert("RGB")
    width, height = image.size
    if width < 2 or height < 2:
        raise ValueError("small")
    scale = min(SIZE / float(height), SIZE / float(width))
    new_w = int(round(width * scale))
    new_h = int(round(height * scale))
    pad_x = (SIZE - new_w) / 2.0
    pad_y = (SIZE - new_h) / 2.0
    left = int(round(pad_x - 0.1))
    top = int(round(pad_y - 0.1))
    resample = Image.Resampling.BILINEAR if hasattr(Image, "Resampling") else Image.BILINEAR
    resized = image.resize((new_w, new_h), resample)
    canvas = Image.new("RGB", (SIZE, SIZE), (114, 114, 114))
    canvas.paste(resized, (left, top))
    pixels = np.asarray(canvas, dtype=np.float32) / 255.0
    chw = np.ascontiguousarray(np.transpose(pixels, (2, 0, 1)))
    return chw, width, height, scale, float(left), float(top)


def as_rows(array, width):
    import numpy as np

    rows = np.array(array, dtype=np.float32, copy=True)
    if rows.ndim == 3:
        rows = rows[0]
    if rows.ndim == 2 and rows.shape[-1] != width and rows.shape[0] == width:
        rows = rows.T
    return rows


def nms(boxes, scores, iou_thresh):
    import numpy as np

    order = scores.argsort()[::-1]
    keep = []
    while len(order):
        i = int(order[0])
        keep.append(i)
        if len(order) == 1:
            break
        rest = order[1:]
        xx1 = np.maximum(boxes[i, 0], boxes[rest, 0])
        yy1 = np.maximum(boxes[i, 1], boxes[rest, 1])
        xx2 = np.minimum(boxes[i, 2], boxes[rest, 2])
        yy2 = np.minimum(boxes[i, 3], boxes[rest, 3])
        inter = np.maximum(0, xx2 - xx1) * np.maximum(0, yy2 - yy1)
        area_i = max(0.0, float(boxes[i, 2] - boxes[i, 0])) * max(0.0, float(boxes[i, 3] - boxes[i, 1]))
        area_r = np.maximum(0, boxes[rest, 2] - boxes[rest, 0]) * np.maximum(0, boxes[rest, 3] - boxes[rest, 1])
        union = area_i + area_r - inter
        iou = np.where(union > 0, inter / union, 0)
        order = rest[iou <= iou_thresh]
    return keep


def infer(net, chw, input_blob, box_blob, score_blob):
    import ncnn
    import numpy as np

    mat = ncnn.Mat(chw)
    ex = net.create_extractor()
    ex.input(input_blob, mat)
    ret_b, boxes = ex.extract(box_blob)
    ret_s, scores = ex.extract(score_blob)
    if ret_b != 0 or ret_s != 0:
        raise RuntimeError("extract")
    box_np = np.array(boxes.numpy(), copy=True)
    score_np = np.array(scores.numpy(), copy=True)
    del boxes, scores, ex, mat
    return box_np, score_np


def detections_of(box_arr, score_arr, width, height, scale, left, top, floor):
    import numpy as np

    boxes = as_rows(box_arr, 4)
    scores = as_rows(score_arr, 80)
    if boxes.ndim != 2 or scores.ndim != 2 or scores.size == 0 or boxes.shape[0] != scores.shape[0]:
        return []
    if boxes.shape[1] < 4 or scores.shape[1] < 80:
        return []
    if float(np.nanmax(scores)) > 1.0:
        scores = 1.0 / (1.0 + np.exp(-scores))
    class_id = scores[:, :80].argmax(axis=1)
    class_score = scores[:, :80].max(axis=1)
    floor = score_floor(floor)
    found = []
    for cls in range(80):
        which = np.where((class_id == cls) & (class_score >= floor))[0]
        if len(which) == 0:
            continue
        kept = nms(boxes[which, :4], class_score[which], 0.5)
        for local in kept:
            i = int(which[local])
            x1 = (float(boxes[i, 0]) - left) / scale / float(width)
            y1 = (float(boxes[i, 1]) - top) / scale / float(height)
            x2 = (float(boxes[i, 2]) - left) / scale / float(width)
            y2 = (float(boxes[i, 3]) - top) / scale / float(height)
            x1 = min(1.0, max(0.0, x1))
            y1 = min(1.0, max(0.0, y1))
            x2 = min(1.0, max(0.0, x2))
            y2 = min(1.0, max(0.0, y2))
            w = x2 - x1
            h = y2 - y1
            if w < 0.005 or h < 0.005:
                continue
            found.append({
                "label": NAMES[cls],
                "confidence": round(float(class_score[i]), 4),
                "x": round(x1, 4),
                "y": round(y1, 4),
                "w": round(w, 4),
                "h": round(h, 4),
            })
    found.sort(key=lambda item: item["confidence"], reverse=True)
    return found[:12]


def load_net():
    import ncnn

    param, weights = model_files()
    if not os.path.isfile(param) or not os.path.isfile(weights):
        say({"ok": False, "error": "no-model"})
        return None
    index, name = pick_graphics(ncnn)
    if index is None:
        say({"ok": False, "error": "no-card"})
        return None
    text = open(param, "r", encoding="utf-8", errors="replace").read()
    input_blob, box_blob, score_blob = graph_names(text)
    net = ncnn.Net()
    net.opt.use_vulkan_compute = True
    # This card's packed fp16 and subgroup shaders fault. Plain fp32 is the stable path.
    net.opt.use_fp16_packed = False
    net.opt.use_fp16_storage = False
    net.opt.use_fp16_arithmetic = False
    net.opt.use_packing_layout = False
    net.opt.use_subgroup_ops = False
    net.opt.use_int8_packed = False
    net.opt.use_int8_storage = False
    net.opt.use_int8_arithmetic = False
    net.opt.use_int8_inference = False
    net.opt.use_winograd_convolution = False
    net.opt.use_winograd23_convolution = False
    net.opt.use_winograd43_convolution = False
    net.opt.use_winograd63_convolution = False
    net.set_vulkan_device(index)
    if net.load_param(param) != 0 or net.load_model(weights) != 0:
        say({"ok": False, "error": "load-failed"})
        return None
    blank = __import__("numpy").full((3, SIZE, SIZE), 114.0 / 255.0, dtype=__import__("numpy").float32)
    infer(net, blank, input_blob, box_blob, score_blob)
    say({"ok": True, "ready": True, "device": name})
    return net, input_blob, box_blob, score_blob


def main():
    if len(NAMES) != 80:
        say({"ok": False, "error": "load-failed"})
        return 1
    loaded = load_net()
    if loaded is None:
        return 1
    net, input_blob, box_blob, score_blob = loaded
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            path = req.get("path") or ""
            if not path:
                raise ValueError("missing path")
            chw, width, height, scale, left, top = prepare(path)
            box_arr, score_arr = infer(net, chw, input_blob, box_blob, score_blob)
            found = detections_of(box_arr, score_arr, width, height, scale, left, top, req.get("floor", 0.20))
            say({"ok": True, "detections": found})
        except Exception:
            say({"ok": False, "error": "look-failed"})
    return 0


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--check-devices":
        check_graphics_choice()
        if score_floor(0.05) != 0.20 or score_floor("nope") != 0.20 or score_floor(0.50) != 0.50 or score_floor(1.2) != 0.90:
            raise SystemExit("floor")
        print("device-choice-ok")
        sys.exit(0)
    sys.exit(main())

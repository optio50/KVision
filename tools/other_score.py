#!/usr/bin/env python3
"""Score one JPEG per line. The model stays loaded.

Each stdin line is {"path": "/path/to.jpg"}.
Each stdout line is {"ok": true, "detections": [{"label": "car", "confidence": 0.42}]}
or {"ok": false, "error": "..."}.

The program decides the stored tag. This process only returns labels and scores.
It uses the CPU. A graphics device is not selected.
"""

import ast
import json
import os
import sys

os.environ["SPARROW_ENGINE_DEVICE"] = "cpu"
os.environ.pop("CUDA_VISIBLE_DEVICES", None)

MODEL = "yolo26n"
SIZE = 640
THRESHOLD = 0.05


def model_path():
    root = os.environ.get("SPARROW_ENGINE_MODEL_DIR") or os.path.expanduser(
        "~/.local/share/kvision/other-score/models")
    return os.path.join(root, MODEL, MODEL + ".onnx")


def class_names(session):
    raw = session.get_modelmeta().custom_metadata_map.get("names", "")
    parsed = ast.literal_eval(raw)
    if isinstance(parsed, dict):
        return {int(key): str(value) for key, value in parsed.items()}
    return {index: str(value) for index, value in enumerate(parsed)}


def letterbox(image):
    from PIL import Image

    width, height = image.size
    scale = min(SIZE / height, SIZE / width)
    new_w = int(round(width * scale))
    new_h = int(round(height * scale))
    pad_x = (SIZE - new_w) / 2.0
    pad_y = (SIZE - new_h) / 2.0
    left = int(round(pad_x - 0.1))
    top = int(round(pad_y - 0.1))
    resized = image.resize((new_w, new_h), Image.Resampling.BILINEAR)
    canvas = Image.new("RGB", (SIZE, SIZE), (114, 114, 114))
    canvas.paste(resized, (left, top))
    return canvas


def image_batch(path):
    import numpy as np
    from PIL import Image

    image = Image.open(path).convert("RGB")
    pixels = np.asarray(letterbox(image), dtype=np.float32) / 255.0
    return np.ascontiguousarray(np.transpose(pixels, (2, 0, 1))[None, ...])


def rows_of(output):
    import numpy as np

    rows = np.asarray(output)
    if rows.ndim == 3:
        rows = rows[0]
    if rows.ndim == 2 and rows.shape[0] == 6 and rows.shape[1] != 6:
        rows = rows.T
    return rows


def main():
    try:
        import onnxruntime as ort

        path = model_path()
        if not os.path.isfile(path):
            raise FileNotFoundError(path)
        session = ort.InferenceSession(path, providers=["CPUExecutionProvider"])
        names = class_names(session)
        input_name = session.get_inputs()[0].name
    except Exception as exc:
        sys.stdout.write(json.dumps({"ok": False, "error": str(exc)}) + "\n")
        sys.stdout.flush()
        return 1
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
            path = req.get("path") or ""
            if not path:
                raise ValueError("missing path")
            output = session.run(None, {input_name: image_batch(path)})[0]
            found = []
            for row in rows_of(output):
                confidence = float(row[4])
                if confidence < THRESHOLD:
                    continue
                label = names.get(int(round(float(row[5]))), "")
                if not label:
                    continue
                found.append({"label": label, "confidence": confidence})
            sys.stdout.write(json.dumps({"ok": True, "detections": found}) + "\n")
        except Exception as exc:
            sys.stdout.write(json.dumps({"ok": False, "error": str(exc)}) + "\n")
        sys.stdout.flush()
    return 0


if __name__ == "__main__":
    sys.exit(main())

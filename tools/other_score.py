#!/usr/bin/env python3
"""Score one JPEG per line. The model stays loaded.

Each stdin line is {"path": "/path/to.jpg"}.
Each stdout line is {"ok": true, "detections": [{"label": "car", "confidence": 0.42}]}
or {"ok": false, "error": "..."}.

The program decides the stored tag. This process only returns the boxes.
It uses the CPU build. A graphics device is not selected.
"""

import json
import os
import sys

os.environ["SPARROW_ENGINE_DEVICE"] = "cpu"
os.environ.pop("CUDA_VISIBLE_DEVICES", None)

MODEL = "MDV6-yolov10-c"


def main():
    try:
        import sparrow_engine as spe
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
            found = []
            for result in spe.detect(path, model=MODEL, threshold=0.05, recursive=False):
                for det in result.detections:
                    found.append({"label": det.label, "confidence": float(det.confidence)})
            sys.stdout.write(json.dumps({"ok": True, "detections": found}) + "\n")
        except Exception as exc:
            sys.stdout.write(json.dumps({"ok": False, "error": str(exc)}) + "\n")
        sys.stdout.flush()
    return 0


if __name__ == "__main__":
    sys.exit(main())

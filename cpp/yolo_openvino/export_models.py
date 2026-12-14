"""Pobiera YOLO11n (PyTorch) i konwertuje go do formatu OpenVINO (FP32 i FP16).

Dodatkowo kopiuje zdjecia testowe z pakietu ultralytics i zapisuje wykrycia
oryginalnego modelu PyTorch jako punkt odniesienia dla testow w C++.

Uruchomienie (z folderu yolo_openvino):
    ..\\..\\python\\.venv\\Scripts\\python.exe export_models.py
"""
import os
import shutil
from pathlib import Path

os.environ.setdefault("YOLO_AUTOINSTALL", "False")  # nie instaluj niczego samodzielnie

from ultralytics import YOLO, settings  # noqa: E402
from ultralytics.utils import ASSETS  # noqa: E402

ROOT = Path(__file__).resolve().parent
MODELS = ROOT / "models"
IMAGES = ROOT / "images"
TESTS = ROOT / "tests"
MODEL_NAME = "yolo11n"

settings.update({"sync": False})  # wylacz wysylanie anonimowych statystyk do Ultralytics


def export_openvino(model, half):
    target = MODELS / f"{MODEL_NAME}_{'fp16' if half else 'fp32'}"
    options = {"quantize": 16} if half else {}
    exported = Path(model.export(format="openvino", imgsz=640, dynamic=False, **options))
    if target.exists():
        shutil.rmtree(target)
    shutil.move(str(exported), target)
    print(f"Zapisano model OpenVINO: {target.relative_to(ROOT)}")
    return target


def save_reference(model, image_name):
    # rect=False: kwadratowe wejscie 640x640 z ramka, tak jak w modelu OpenVINO (domyslnie PyTorch dostalby 640x480)
    result = model.predict(IMAGES / image_name, imgsz=640, conf=0.25, iou=0.7, rect=False, device="cpu", verbose=False)[0]
    lines = ["# class_id score x1 y1 x2 y2 (oryginalny model PyTorch)"]
    for box, cls, conf in zip(result.boxes.xyxy.tolist(), result.boxes.cls.tolist(), result.boxes.conf.tolist()):
        lines.append(f"{int(cls)} {conf:.4f} " + " ".join(f"{v:.2f}" for v in box))
    path = TESTS / f"reference_{Path(image_name).stem}.txt"
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Zapisano {len(lines) - 1} wykryc odniesienia: {path.relative_to(ROOT)}")


def main():
    MODELS.mkdir(exist_ok=True)
    IMAGES.mkdir(exist_ok=True)
    TESTS.mkdir(exist_ok=True)

    for name in ("bus.jpg", "zidane.jpg"):
        shutil.copy(ASSETS / name, IMAGES / name)

    model = YOLO(str(MODELS / f"{MODEL_NAME}.pt"))  # pobiera wagi, jesli ich nie ma
    export_openvino(model, half=False)
    export_openvino(model, half=True)

    for name in ("bus.jpg", "zidane.jpg"):
        save_reference(model, name)


if __name__ == "__main__":
    main()

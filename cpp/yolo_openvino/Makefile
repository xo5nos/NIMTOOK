# YOLO11n + OpenVINO + OpenCV w C++, kompilator MinGW g++
#
#   mingw32-make          buduje programy do folderu bin
#   mingw32-make test     uruchamia testy
#   mingw32-make run      CPU vs GPU na images/bus.jpg (wlasne zdjecie: mingw32-make run IMAGE=sciezka.jpg)
#   mingw32-make bench    benchmark CPU vs iGPU, FP32 vs FP16 -> results/RESULTS.md i results/benchmark.png
#
#   mingw32-make models   (jednorazowo) konwersja YOLO11n z PyTorch do formatu OpenVINO.
#                         Gotowe modele juz sa w folderze models. Plik .pt da sie przekonwertowac
#                         tylko narzedziami Pythona (Ultralytics), dlatego tylko ten krok nie jest w C++.

OV_DIR     = $(abspath ../../python/.venv/Lib/site-packages/openvino)
OPENCV_DIR = C:/msys64/ucrt64
PYTHON     = ../../python/.venv/Scripts/python.exe

CXXFLAGS = -std=c++20 -O2 -Wall -Wextra -Isrc -isystem $(OV_DIR)/include -isystem $(OPENCV_DIR)/include/opencv5
# OpenCV podajemy pelnymi sciezkami, a nie przez -L: inaczej linker wzialby z MSYS2
# takze biblioteki startowe MinGW, ktore nie pasuja do naszego kompilatora.
LIBS = -L$(OV_DIR)/libs -lopenvino_c $(foreach m,highgui imgcodecs imgproc core,$(OPENCV_DIR)/lib/libopencv_$(m).dll.a)

# Programy potrzebuja DLL-i OpenVINO i OpenCV.
export PATH := $(OV_DIR)/libs;$(OPENCV_DIR)/bin;$(PATH)

COMMON = src/yolo.cpp src/yolo.hpp src/ov_wrapper.hpp

all: bin/yolo_detect.exe bin/yolo_benchmark.exe bin/tests.exe

bin/yolo_detect.exe: src/main.cpp $(COMMON) | bin
	g++ $(CXXFLAGS) src/main.cpp src/yolo.cpp -o $@ $(LIBS)

bin/yolo_benchmark.exe: src/benchmark.cpp src/chart.hpp $(COMMON) | bin
	g++ $(CXXFLAGS) src/benchmark.cpp src/yolo.cpp -o $@ $(LIBS)

bin/tests.exe: tests/tests.cpp $(COMMON) | bin
	g++ $(CXXFLAGS) tests/tests.cpp src/yolo.cpp -o $@ $(LIBS)

bin:
	mkdir bin

test: bin/tests.exe
	bin\tests.exe

IMAGE = images/bus.jpg
run: bin/yolo_detect.exe
	bin\yolo_detect.exe $(IMAGE)

bench: bin/yolo_benchmark.exe
	bin\yolo_benchmark.exe

models:
	$(PYTHON) export_models.py

clean:
	if exist bin rmdir /s /q bin

.PHONY: all test run bench models clean

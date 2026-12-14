// Testy detektora YOLO. Uruchamiac z folderu yolo_openvino:  mingw32-make test
#include "yolo.hpp"

#include <opencv2/imgcodecs.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Gdy warunek nie jest spelniony, test konczy sie bledem z numerem linii i trescia warunku.
#define CHECK(condition) \
    if (!(condition)) throw std::runtime_error("linia " + std::to_string(__LINE__) + ": " #condition)

namespace {

const std::string kFp32 = "models/yolo11n_fp32/yolo11n.xml";
const std::string kFp16 = "models/yolo11n_fp16/yolo11n.xml";

bool near(double a, double b, double tolerance = 1e-4) { return std::abs(a - b) <= tolerance; }

// To samo wykrycie: ta sama klasa, ramka prawie w tym samym miejscu i podobna pewnosc.
bool same(const yolo::Detection& a, const yolo::Detection& b) {
    return a.class_id == b.class_id && yolo::iou(a.box, b.box) > 0.9f && near(a.score, b.score, 0.05);
}

bool contains(const std::vector<yolo::Detection>& list, const yolo::Detection& wanted) {
    for (const yolo::Detection& d : list) {
        if (same(d, wanted)) return true;
    }
    return false;
}

// Oba wyniki maja te same pewne wykrycia (slabe, ponizej 0.3, moga sie roznic miedzy urzadzeniami).
void check_same(const std::vector<yolo::Detection>& a, const std::vector<yolo::Detection>& b) {
    for (const yolo::Detection& d : a) CHECK(d.score < 0.3f || contains(b, d));
    for (const yolo::Detection& d : b) CHECK(d.score < 0.3f || contains(a, d));
}

// Wykrycia oryginalnego modelu PyTorch zapisane przez export_models.py, wiersz: "klasa pewnosc x1 y1 x2 y2".
std::vector<yolo::Detection> load_reference(const std::string& name) {
    std::ifstream file("tests/reference_" + name + ".txt");
    std::string header;
    std::getline(file, header);  // pierwsza linia to opis kolumn

    std::vector<yolo::Detection> detections;
    yolo::Detection d{};
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    while (file >> d.class_id >> d.score >> x1 >> y1 >> x2 >> y2) {
        d.box = cv::Rect2f(cv::Point2f(x1, y1), cv::Point2f(x2, y2));
        detections.push_back(d);
    }
    CHECK(!detections.empty());
    return detections;
}

// ------------------------------------------------------------ czesci detektora (bez sieci)

void test_iou() {
    CHECK(near(yolo::iou({0, 0, 10, 10}, {0, 0, 10, 10}), 1));    // identyczne
    CHECK(near(yolo::iou({0, 0, 10, 10}, {20, 20, 10, 10}), 0));  // rozlaczne
    CHECK(near(yolo::iou({0, 0, 2, 2}, {1, 0, 2, 2}), 1.0 / 3));  // czesc wspolna 2, razem 6
}

void test_nms() {
    const yolo::Detection weaker{{0, 0, 10, 10}, 0, 0.8f};
    const yolo::Detection stronger{{1, 0, 10, 10}, 0, 0.9f};
    const yolo::Detection other_class{{1, 0, 10, 10}, 5, 0.9f};
    CHECK(yolo::nms({weaker, stronger}).size() == 1);       // ta sama klasa: zostaje jedna ramka...
    CHECK(yolo::nms({weaker, stronger})[0].score == 0.9f);  // ...ta pewniejsza
    CHECK(yolo::nms({weaker, other_class}).size() == 2);    // rozne klasy: zostaja obie
}

void test_preprocess_portrait_photo() {
    // bus.jpg ma 810 x 1080 -> zmniejszone do 480 x 640, po bokach po 80 px szarej ramki
    std::vector<float> input(3 * 640 * 640);
    const yolo::Letterbox lb = yolo::preprocess(cv::Mat::zeros(1080, 810, CV_8UC3), {640, 640}, input.data());
    CHECK(lb.size == cv::Size(480, 640));
    CHECK(lb.pad == cv::Point(80, 0));
}

void test_preprocess_pixels() {
    // Zdjecie 4 x 2 w kolorze BGR (10, 20, 30) -> wejscie 8 x 8: skala 2, po 2 px szarej ramki u gory i u dolu.
    std::vector<float> input(3 * 8 * 8);
    yolo::preprocess(cv::Mat(2, 4, CV_8UC3, cv::Scalar(10, 20, 30)), {8, 8}, input.data());
    auto pixel = [&](int channel, int y, int x) { return input[channel * 64 + y * 8 + x]; };
    CHECK(near(pixel(0, 4, 4), 30 / 255.0));   // kanal 0 = R (w BGR byl ostatni)
    CHECK(near(pixel(2, 4, 4), 10 / 255.0));   // kanal 2 = B
    CHECK(near(pixel(1, 0, 0), 114 / 255.0));  // szara ramka
}

void test_decode() {
    // Zdjecie 1280 x 960 w wejsciu 640 x 640: skala 0.5 i 80 px ramki u gory.
    // Siec zna 3 klasy i zwrocila 2 kandydatow (kolumny):
    float values[7][2] = {
        {320, 10},     // cx
        {320, 10},     // cy
        {64, 4},       // w
        {128, 4},      // h
        {0.1f, 0.1f},  // pewnosc klasy 0
        {0.9f, 0.1f},  // pewnosc klasy 1
        {0.2f, 0.1f},  // pewnosc klasy 2
    };
    const cv::Mat output(7, 2, CV_32F, values);
    const yolo::Letterbox lb{0.5f, {640, 480}, {0, 80}};
    const auto detections = yolo::decode(output, lb, {1280, 960});
    CHECK(detections.size() == 1);  // drugi kandydat ma za mala pewnosc
    CHECK(detections[0].class_id == 1);
    CHECK(detections[0].box == cv::Rect2f(576, 352, 128, 256));
}

void test_class_names() {
    const auto names = yolo::load_class_names(kFp32);
    CHECK(names.size() == 80);
    CHECK(names[0] == "person" && names[5] == "bus");
}

// ------------------------------------------------------------ caly detektor (siec w OpenVINO)

void test_cpu_same_as_pytorch() {
    ovw::Core core;
    yolo::Detector detector(core, kFp32, "CPU");
    for (const std::string name : {"bus", "zidane"}) {
        const auto reference = load_reference(name);
        const auto detections = detector.detect(cv::imread("images/" + name + ".jpg"));
        CHECK(detections.size() == reference.size());
        check_same(reference, detections);
    }
}

void test_fp16_same_as_fp32() {
    ovw::Core core;
    yolo::Detector fp32(core, kFp32, "CPU");
    yolo::Detector fp16(core, kFp16, "CPU");
    const cv::Mat image = cv::imread("images/bus.jpg");
    check_same(fp32.detect(image), fp16.detect(image));
}

void test_gpu_same_as_cpu() {
    ovw::Core core;
    const auto devices = core.devices();
    if (std::find(devices.begin(), devices.end(), "GPU") == devices.end()) {
        std::printf("         brak GPU - test pominiety\n");
        return;
    }
    yolo::Detector cpu(core, kFp32, "CPU");
    yolo::Detector gpu(core, kFp32, "GPU");  // kompilacja na iGPU trwa ok. 40 s
    const cv::Mat image = cv::imread("images/bus.jpg");
    check_same(cpu.detect(image), gpu.detect(image));
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // wypisuj od razu, bez bufora
    const std::vector<std::pair<std::string, void (*)()>> tests = {
        {"iou: jak bardzo nachodza na siebie ramki", test_iou},
        {"nms: usuwa duplikaty tej samej klasy", test_nms},
        {"preprocess: zdjecie pionowe -> szara ramka po bokach", test_preprocess_portrait_photo},
        {"preprocess: RGB, kanal po kanale, szara ramka", test_preprocess_pixels},
        {"decode: ramka wraca do pikseli zdjecia", test_decode},
        {"nazwy klas z metadata.yaml", test_class_names},
        {"OpenVINO na CPU = oryginalny model PyTorch", test_cpu_same_as_pytorch},
        {"model FP16 = model FP32", test_fp16_same_as_fp32},
        {"GPU = CPU", test_gpu_same_as_cpu},
    };

    int failed = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::printf("[ OK   ] %s\n", name.c_str());
        } catch (const std::exception& e) {
            std::printf("[ BLAD ] %s\n         %s\n", name.c_str(), e.what());
            ++failed;
        }
    }
    std::printf("\nTestow: %zu, bledow: %d\n", tests.size(), failed);
    return failed == 0 ? 0 : 1;
}

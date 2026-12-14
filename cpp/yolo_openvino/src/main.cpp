// Porownanie CPU i GPU na jednym zdjeciu: YOLO11n + OpenVINO + OpenCV.
//
// Uzycie:     yolo_detect.exe [zdjecie] [model]
// Domyslnie:  yolo_detect.exe images/bus.jpg models/yolo11n_fp32/yolo11n.xml
//
// Ten sam model wykrywa obiekty na CPU i na GPU (kompilacja na iGPU trwa ok. 40 s).
// Nad kazdym obiektem pojawiaja sie wyniki z obu urzadzen, np.:
//   CPU Person 90.1% | 31.3ms | 68% faster
//   GPU Person 90.0% | 99.0ms
// czyli: nazwa, pewnosc, sredni czas obliczen sieci i o ile szybsze bylo szybsze urzadzenie.
// Wynik: okno oraz plik results/<zdjecie>_cpu_vs_gpu.jpg
#include "yolo.hpp"

#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

const int kRuns = 10;  // ile razy mierzymy czas na kazdym urzadzeniu (bierzemy srednia)

struct Device {
    std::string name;
    cv::Scalar color;  // kolor podpisu (B, G, R)
};
const std::vector<Device> kDevices = {
    {"CPU", cv::Scalar(235, 195, 75)},  // niebieski
    {"GPU", cv::Scalar(40, 225, 110)},  // zielony
};

struct DeviceResult {
    Device device;
    std::vector<yolo::Detection> detections;
    double inference_ms = 0;  // sredni czas obliczen sieci
};

DeviceResult detect_on(const ovw::Core& core, const Device& device, const std::string& model_path,
                       const cv::Mat& image) {
    std::printf("%s = %s, kompilacja modelu...\n", device.name.c_str(), core.device_name(device.name).c_str());
    yolo::Detector detector(core, model_path, device.name);
    detector.detect(image);  // rozgrzewka: pierwsze wykrywanie jest zawsze wolniejsze

    DeviceResult result;
    result.device = device;
    for (int i = 0; i < kRuns; ++i) {
        result.detections = detector.detect(image);
        result.inference_ms += detector.timings().inference_ms / kRuns;
    }
    std::printf("%s: siec liczy %.1f ms, wykryto %zu obiektow\n\n", device.name.c_str(), result.inference_ms,
                result.detections.size());
    return result;
}

// Ten sam obiekt na liscie innego urzadzenia: ta sama klasa i najbardziej pokrywajaca sie ramka.
const yolo::Detection* find_match(const std::vector<yolo::Detection>& list, const yolo::Detection& object) {
    const yolo::Detection* best = nullptr;
    float best_iou = 0.5f;  // ramki musza pokrywac sie co najmniej w polowie
    for (const yolo::Detection& d : list) {
        const float overlap = yolo::iou(d.box, object.box);
        if (d.class_id == object.class_id && overlap > best_iou) {
            best = &d;
            best_iou = overlap;
        }
    }
    return best;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // wypisuj od razu, bez bufora
    const std::string image_path = argc > 1 ? argv[1] : "images/bus.jpg";
    const std::string model_path = argc > 2 ? argv[2] : "models/yolo11n_fp32/yolo11n.xml";

    try {
        cv::Mat image = cv::imread(image_path);
        if (image.empty()) {
            throw std::runtime_error("Nie mozna wczytac zdjecia " + image_path);
        }

        // 1. Wykrywanie na kazdym dostepnym urzadzeniu.
        ovw::Core core;
        const std::vector<std::string> available = core.devices();
        std::vector<DeviceResult> results;
        for (const Device& device : kDevices) {
            if (std::find(available.begin(), available.end(), device.name) != available.end()) {
                results.push_back(detect_on(core, device, model_path, image));
            }
        }

        // 2. Ktore urzadzenie jest szybsze i o ile procent.
        auto by_time = [](const DeviceResult& a, const DeviceResult& b) { return a.inference_ms < b.inference_ms; };
        const DeviceResult& fastest = *std::min_element(results.begin(), results.end(), by_time);
        const DeviceResult& slowest = *std::max_element(results.begin(), results.end(), by_time);
        const long faster_percent = std::lround(100 * (1 - fastest.inference_ms / slowest.inference_ms));

        // 3. Nad kazdym obiektem podpisy ze wszystkich urzadzen, ktore go wykryly.
        std::vector<std::string> names = yolo::load_class_names(model_path);
        for (std::string& name : names) {
            name[0] = std::toupper(name[0]);  // "person" -> "Person"
        }
        for (const yolo::Detection& object : results[0].detections) {
            std::vector<yolo::Label> labels;
            for (const DeviceResult& r : results) {
                const yolo::Detection* match = find_match(r.detections, object);
                if (match == nullptr) {
                    continue;  // to urzadzenie tego obiektu nie wykrylo
                }
                std::string text = std::format("{} {} {:.1f}% | {:.1f}ms", r.device.name, names[object.class_id],
                                               match->score * 100, r.inference_ms);
                if (&r == &fastest && faster_percent > 0) {
                    text += std::format(" | {}% faster", faster_percent);
                }
                std::printf("%s\n", text.c_str());
                labels.push_back({text, r.device.color});
            }
            yolo::draw_box(image, object.box, results[0].device.color, labels);
        }

        // 4. Zapis i okno (zmniejszone, zeby zmiescilo sie na ekranie).
        std::filesystem::create_directories("results");
        const std::string output = "results/" + std::filesystem::path(image_path).stem().string() + "_cpu_vs_gpu.jpg";
        cv::imwrite(output, image);
        std::printf("\nZapisano %s. Dowolny klawisz zamyka okno.\n", output.c_str());

        cv::namedWindow(output, cv::WINDOW_NORMAL);
        const double fit = std::min(1.0, 900.0 / image.rows);
        cv::resizeWindow(output, static_cast<int>(image.cols * fit), static_cast<int>(image.rows * fit));
        cv::imshow(output, image);
        cv::waitKey(0);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Blad: %s\n", e.what());
        return 1;
    }
    return 0;
}

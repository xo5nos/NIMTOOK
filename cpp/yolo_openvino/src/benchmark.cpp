// Benchmark YOLO11n w OpenVINO: model FP32 i FP16, na kazdym urzadzeniu (CPU, iGPU), w dwoch trybach:
//   LATENCY    - jedno zdjecie naraz; mierzymy caly czas wykrywania (przygotowanie + siec + wynik),
//   THROUGHPUT - kilka zdjec liczonych jednoczesnie; mierzymy, ile zdjec na sekunde.
// Wynik: tabela w konsoli i w results/RESULTS.md oraz wykres results/benchmark.png.
#include "chart.hpp"
#include "yolo.hpp"

#include <opencv2/imgcodecs.hpp>

#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct Model {
    std::string name;  // jak zapisane sa wagi: FP32 (32 bity) albo FP16 (16 bitow)
    std::string path;
};
const std::vector<Model> kModels = {
    {"FP32", "models/yolo11n_fp32/yolo11n.xml"},
    {"FP16", "models/yolo11n_fp16/yolo11n.xml"},
};
const int kIterations = 100;  // LATENCY: ile razy wykrywamy obiekty
const double kSeconds = 10;   // THROUGHPUT: jak dlugo liczymy

struct Result {
    std::string model;        // FP32 albo FP16
    std::string device;       // CPU albo GPU
    std::string mode;         // LATENCY albo THROUGHPUT
    std::string precision;    // w jakiej precyzji urzadzenie naprawde liczy (f32 albo f16)
    int requests = 1;         // ile zdjec liczonych jednoczesnie
    double compile_ms = 0;    // przygotowanie modelu na urzadzenie
    double inference_ms = 0;  // sama siec, srednio (tylko LATENCY)
    double total_ms = 0;      // cale wykrywanie, srednio (tylko LATENCY)
    double fps = 0;           // zdjec na sekunde
};

Result measure_latency(const ovw::Core& core, const Model& model, const std::string& device, const cv::Mat& image) {
    Result r;
    r.model = model.name;
    r.device = device;
    r.mode = "LATENCY";
    yolo::Stopwatch compile_time;
    yolo::Detector detector(core, model.path, device, "LATENCY");
    r.compile_ms = compile_time.ms();
    r.precision = detector.compiled_model().property(ov_property_key_hint_inference_precision);

    for (int i = 0; i < 5; ++i) {
        detector.detect(image);  // rozgrzewka: pierwsze wykrywania sa wolniejsze
    }
    for (int i = 0; i < kIterations; ++i) {
        detector.detect(image);
        r.inference_ms += detector.timings().inference_ms / kIterations;
        r.total_ms += detector.timings().total_ms() / kIterations;
    }
    r.fps = 1000 / r.total_ms;
    return r;
}

Result measure_throughput(const ovw::Core& core, const Model& model, const std::string& device,
                          const cv::Mat& image) {
    Result r;
    r.model = model.name;
    r.device = device;
    r.mode = "THROUGHPUT";
    yolo::Stopwatch compile_time;
    yolo::Detector detector(core, model.path, device, "THROUGHPUT");
    r.compile_ms = compile_time.ms();
    const ovw::CompiledModel& compiled = detector.compiled_model();
    r.precision = compiled.property(ov_property_key_hint_inference_precision);
    // OpenVINO samo podpowiada, ile zapytan naraz najlepiej wykorzysta urzadzenie.
    r.requests = std::stoi(compiled.property(ov_property_key_optimal_number_of_infer_requests));

    // Kazde zapytanie dostaje to samo zdjecie, przygotowane raz.
    std::vector<ovw::InferRequest> requests;
    for (int i = 0; i < r.requests; ++i) {
        requests.push_back(compiled.create_infer_request());
        yolo::preprocess(image, detector.input_size(), requests.back().input().data());
        requests.back().infer();  // rozgrzewka
    }

    // Wszystkie zapytania licza jednoczesnie. Gdy ktores skonczy, od razu zaczyna od nowa.
    for (ovw::InferRequest& request : requests) {
        request.start_async();
    }
    yolo::Stopwatch time;
    size_t done = 0;
    while (time.ms() < kSeconds * 1000) {
        ovw::InferRequest& request = requests[done % requests.size()];
        request.wait();
        request.start_async();
        ++done;
    }
    r.fps = done * 1000 / time.ms();

    for (ovw::InferRequest& request : requests) {
        request.wait();  // dokonczenie rozpoczetych obliczen
    }
    return r;
}

// ------------------------------------------------------------ tabela i wykres

const std::string kTableHeader =
    "| Model | Urzadzenie | Tryb | Obliczenia | Zapytania | Kompilacja [s] | Siec [ms] | Calosc [ms] | Zdjec/s |\n"
    "|---|---|---|---|---|---|---|---|---|";

// Liczba z jedna cyfra po przecinku albo "-", gdy w tym trybie jej nie mierzymy.
std::string number_or_dash(double value) { return value > 0 ? std::format("{:.1f}", value) : "-"; }

std::string table_row(const Result& r) {
    return std::format("| {} | {} | {} | {} | {} | {:.1f} | {} | {} | {:.1f} |", r.model, r.device, r.mode,
                       r.precision, r.requests, r.compile_ms / 1000, number_or_dash(r.inference_ms),
                       number_or_dash(r.total_ms), r.fps);
}

void save_chart(const std::vector<Result>& results, const std::string& path) {
    std::vector<chart::Bar> latency, throughput, compile;
    for (const Result& r : results) {
        const std::string label = r.model + " " + r.device;
        // Kolory (B, G, R) jak na zdjeciu z yolo_detect: CPU niebieski, GPU zielony.
        const cv::Scalar color = r.device == "GPU" ? cv::Scalar(40, 225, 110) : cv::Scalar(235, 195, 75);
        if (r.mode == "LATENCY") {
            latency.push_back({label, r.total_ms, color});
            compile.push_back({label, r.compile_ms / 1000, color});
        } else {
            throughput.push_back({label, r.fps, color});
        }
    }
    cv::Mat canvas(560, 1800, CV_8UC3, cv::Scalar::all(255));  // biale tlo, trzy wykresy obok siebie
    chart::draw_bars(canvas, {0, 20, 600, 540}, "Czas na 1 zdjecie [ms]", "LATENCY: mniej = lepiej", latency);
    chart::draw_bars(canvas, {600, 20, 600, 540}, "Zdjec na sekunde", "THROUGHPUT: wiecej = lepiej", throughput);
    chart::draw_bars(canvas, {1200, 20, 600, 540}, "Kompilacja modelu [s]", "mniej = lepiej", compile);
    cv::imwrite(path, canvas);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // wypisuj od razu, bez bufora
    try {
        const cv::Mat image = cv::imread("images/bus.jpg");
        if (image.empty()) {
            throw std::runtime_error("Brak zdjecia images/bus.jpg");
        }

        ovw::Core core;
        for (const std::string& device : core.devices()) {
            std::printf("%s = %s\n", device.c_str(), core.device_name(device).c_str());
        }
        std::printf("\n%s\n", kTableHeader.c_str());

        std::vector<Result> results;
        for (const Model& model : kModels) {
            for (const std::string& device : core.devices()) {
                results.push_back(measure_latency(core, model, device, image));
                std::printf("%s\n", table_row(results.back()).c_str());
                results.push_back(measure_throughput(core, model, device, image));
                std::printf("%s\n", table_row(results.back()).c_str());
            }
        }

        std::filesystem::create_directories("results");
        std::ofstream table("results/RESULTS.md");
        table << kTableHeader << '\n';
        for (const Result& r : results) {
            table << table_row(r) << '\n';
        }
        save_chart(results, "results/benchmark.png");
        std::printf("\nZapisano results/RESULTS.md i results/benchmark.png\n");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Blad: %s\n", e.what());
        return 1;
    }
    return 0;
}

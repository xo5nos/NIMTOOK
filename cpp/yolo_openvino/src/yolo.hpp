// Detektor obiektow YOLO11 (Ultralytics) uruchamiany przez OpenVINO.
// OpenCV zajmuje sie obrazem: skalowaniem, kolorami i rysowaniem ramek.
#pragma once

#include "ov_wrapper.hpp"

#include <opencv2/core.hpp>

#include <chrono>
#include <string>
#include <vector>

namespace yolo {

struct Detection {
    cv::Rect2f box;  // ramka w pikselach zdjecia: x, y (lewy gorny rog), szerokosc, wysokosc
    int class_id;    // numer klasy, np. 0 = person, 5 = bus
    float score;     // pewnosc od 0 do 1
};

// Jak zdjecie zostalo wpasowane w kwadratowe wejscie sieci (640 x 640):
// przeskalowane z zachowaniem proporcji, a reszta wypelniona szara ramka.
struct Letterbox {
    float scale;    // skala zdjecia
    cv::Size size;  // rozmiar zdjecia po przeskalowaniu
    cv::Point pad;  // szerokosc szarej ramki z lewej (x) i u gory (y)
};

// Zdjecie z OpenCV (BGR, bajty 0..255) -> wejscie sieci zapisane do `out`:
// RGB, liczby 0..1, najpierw caly kanal R, potem caly G, potem caly B.
Letterbox preprocess(const cv::Mat& image, cv::Size input, float* out);

// Wyjscie sieci (macierz [4 + liczba_klas] x [liczba_kandydatow]) -> wykrycia w pikselach zdjecia.
std::vector<Detection> decode(const cv::Mat& output, const Letterbox& lb, cv::Size image);

// Jak bardzo nachodza na siebie dwie ramki: 0 = wcale, 1 = identyczne.
float iou(const cv::Rect2f& a, const cv::Rect2f& b);

// Non-Maximum Suppression: z nakladajacych sie ramek tej samej klasy zostawia najpewniejsza.
std::vector<Detection> nms(std::vector<Detection> candidates);

// Nazwy klas z pliku metadata.yaml, ktory Ultralytics zapisal obok modelu.
std::vector<std::string> load_class_names(const std::string& model_path);

// Podpis nad ramka: tekst na kolorowym tle.
struct Label {
    std::string text;
    cv::Scalar color;
};

// Rysuje ramke w kolorze `color`, a nad nia podpisy, jeden pod drugim.
void draw_box(cv::Mat& image, const cv::Rect2f& box, cv::Scalar color, const std::vector<Label>& labels);

// Stoper mierzacy czas w milisekundach.
class Stopwatch {
public:
    double ms() const { return std::chrono::duration<double, std::milli>(Clock::now() - start_).count(); }

    // Czas od startu (albo od poprzedniego lap()) i start od nowa.
    double lap() {
        const double result = ms();
        start_ = Clock::now();
        return result;
    }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_ = Clock::now();
};

struct Timings {
    double preprocess_ms = 0;   // przygotowanie zdjecia (OpenCV)
    double inference_ms = 0;    // obliczenia sieci (OpenVINO)
    double postprocess_ms = 0;  // odczytanie ramek z wyniku sieci
    double total_ms() const { return preprocess_ms + inference_ms + postprocess_ms; }
};

class Detector {
public:
    // mode: "LATENCY" albo "THROUGHPUT" (patrz ovw::Core::compile)
    Detector(const ovw::Core& core, const std::string& model_path, const std::string& device,
             const std::string& mode = "LATENCY");

    std::vector<Detection> detect(const cv::Mat& image);

    const Timings& timings() const { return timings_; }  // czasy ostatniego detect()
    const std::vector<std::string>& class_names() const { return names_; }
    cv::Size input_size() const { return input_size_; }
    const ovw::CompiledModel& compiled_model() const { return model_; }

private:
    ovw::CompiledModel model_;
    ovw::InferRequest request_;
    std::vector<std::string> names_;
    cv::Size input_size_;
    Timings timings_;
};

}  // namespace yolo

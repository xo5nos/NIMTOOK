#include "yolo.hpp"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace yolo {

// Progi takie same jak domyslne w Ultralytics.
constexpr float kMinScore = 0.25f;   // slabsze wykrycia odrzucamy
constexpr float kMaxOverlap = 0.7f;  // ramki tej samej klasy nachodzace bardziej to duplikaty

Letterbox preprocess(const cv::Mat& image, cv::Size input, float* out) {
    // 1. Skala, przy ktorej cale zdjecie miesci sie w wejsciu sieci.
    Letterbox lb;
    lb.scale = std::min(float(input.width) / image.cols, float(input.height) / image.rows);
    lb.size = cv::Size(std::lround(image.cols * lb.scale), std::lround(image.rows * lb.scale));
    // 2. Szara ramka po rowno z obu stron (zaokraglenie jak w Ultralytics).
    lb.pad = cv::Point(std::lround((input.width - lb.size.width) / 2.0 - 0.1),
                       std::lround((input.height - lb.size.height) / 2.0 - 0.1));

    cv::Mat resized, padded, rgb;
    cv::resize(image, resized, lb.size);
    cv::copyMakeBorder(resized, padded,
                       lb.pad.y, input.height - lb.size.height - lb.pad.y,  // gora, dol
                       lb.pad.x, input.width - lb.size.width - lb.pad.x,    // lewo, prawo
                       cv::BORDER_CONSTANT, cv::Scalar(114, 114, 114));

    // 3. BGR -> RGB i bajty 0..255 -> liczby 0..1.
    cv::cvtColor(padded, rgb, cv::COLOR_BGR2RGB);
    rgb.convertTo(rgb, CV_32F, 1.0 / 255);

    // 4. Piksel po pikselu (RGBRGB...) -> kanal po kanale (RR..GG..BB..). cv::split pisze prosto do `out`.
    const int plane = input.area();
    std::vector<cv::Mat> channels = {cv::Mat(input, CV_32F, out), cv::Mat(input, CV_32F, out + plane),
                                     cv::Mat(input, CV_32F, out + 2 * plane)};
    cv::split(rgb, channels);
    return lb;
}

std::vector<Detection> decode(const cv::Mat& output, const Letterbox& lb, cv::Size image) {
    // Po transpozycji kazdy wiersz to jeden kandydat: cx, cy, w, h, pewnosc klasy 0, klasy 1, ...
    const cv::Mat candidates = output.t();
    const cv::Rect2f whole_image(0, 0, image.width, image.height);

    std::vector<Detection> detections;
    for (int i = 0; i < candidates.rows; ++i) {
        const float* row = candidates.ptr<float>(i);
        const float* scores = row + 4;
        const float* best = std::max_element(scores, row + candidates.cols);
        if (*best < kMinScore) {
            continue;
        }
        // Srodek i rozmiar w pikselach wejscia sieci -> prostokat w pikselach oryginalnego zdjecia.
        const float cx = row[0], cy = row[1], w = row[2], h = row[3];
        const cv::Rect2f box((cx - w / 2 - lb.pad.x) / lb.scale, (cy - h / 2 - lb.pad.y) / lb.scale,
                             w / lb.scale, h / lb.scale);
        const int class_id = static_cast<int>(best - scores);
        detections.push_back({box & whole_image, class_id, *best});  // & = przyciecie do zdjecia
    }
    return detections;
}

float iou(const cv::Rect2f& a, const cv::Rect2f& b) {
    const float common = (a & b).area();
    const float total = a.area() + b.area() - common;
    return total > 0 ? common / total : 0;
}

std::vector<Detection> nms(std::vector<Detection> candidates) {
    std::sort(candidates.begin(), candidates.end(),
              [](const Detection& a, const Detection& b) { return a.score > b.score; });

    // Od najpewniejszego: kandydat zostaje, jesli nie nachodzi mocno na wybrane juz wykrycie tej samej klasy.
    std::vector<Detection> kept;
    for (const Detection& candidate : candidates) {
        bool duplicate = false;
        for (const Detection& k : kept) {
            if (k.class_id == candidate.class_id && iou(k.box, candidate.box) > kMaxOverlap) {
                duplicate = true;
            }
        }
        if (!duplicate) {
            kept.push_back(candidate);
        }
    }
    return kept;
}

// Fragment pliku metadata.yaml:
//   names:
//     0: person
//     1: bicycle
std::vector<std::string> load_class_names(const std::string& model_path) {
    const auto path = std::filesystem::path(model_path).parent_path() / "metadata.yaml";
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Brak pliku " + path.string());
    }
    std::vector<std::string> names;
    bool in_names = false;
    for (std::string line; std::getline(file, line);) {
        if (line == "names:") {
            in_names = true;
        } else if (in_names && line.starts_with("  ")) {
            names.push_back(line.substr(line.find(": ") + 2));
        } else if (in_names) {
            break;
        }
    }
    return names;
}

void draw_box(cv::Mat& image, const cv::Rect2f& box, cv::Scalar color, const std::vector<Label>& labels) {
    const cv::Rect frame(box);
    cv::rectangle(image, frame, color, 2);

    // Wielkosc napisu dopasowana do zdjecia, zeby byl czytelny i na malym, i na duzym.
    const int font = cv::FONT_HERSHEY_SIMPLEX;
    const double font_scale = std::max(0.5, image.cols / 1400.0);
    const int thickness = font_scale < 0.8 ? 1 : 2;
    int baseline = 0;
    const int line_height = cv::getTextSize("Ag", font, font_scale, thickness, &baseline).height + baseline + 8;

    // Podpisy jeden pod drugim, tuz nad ramka (albo od gornej krawedzi zdjecia, gdy nad ramka brakuje miejsca).
    int y = std::max(frame.y - line_height * static_cast<int>(labels.size()), 0);
    for (const Label& label : labels) {
        const int width = cv::getTextSize(label.text, font, font_scale, thickness, &baseline).width + 10;
        const int x = std::clamp(frame.x, 0, std::max(image.cols - width, 0));  // nie wychodz za prawa krawedz
        cv::rectangle(image, cv::Rect(x, y, width, line_height), label.color, cv::FILLED);
        cv::putText(image, label.text, cv::Point(x + 5, y + line_height - baseline - 4), font, font_scale,
                    cv::Scalar(0, 0, 0), thickness, cv::LINE_AA);
        y += line_height;
    }
}

Detector::Detector(const ovw::Core& core, const std::string& model_path, const std::string& device,
                   const std::string& mode)
    : model_(core.compile(model_path, device, mode)),
      request_(model_.create_infer_request()),
      names_(load_class_names(model_path)) {
    const std::vector<int> shape = request_.input().shape();  // [1, 3, wysokosc, szerokosc]
    input_size_ = cv::Size(shape[3], shape[2]);
}

std::vector<Detection> Detector::detect(const cv::Mat& image) {
    Stopwatch stopwatch;
    const Letterbox lb = preprocess(image, input_size_, request_.input().data());
    timings_.preprocess_ms = stopwatch.lap();

    request_.infer();
    timings_.inference_ms = stopwatch.lap();

    const ovw::Tensor output = request_.output();
    const std::vector<int> shape = output.shape();  // [1, 4 + liczba_klas, liczba_kandydatow] = [1, 84, 8400]
    const cv::Mat output_matrix(shape[1], shape[2], CV_32F, output.data());
    const std::vector<Detection> detections = nms(decode(output_matrix, lb, image.size()));
    timings_.postprocess_ms = stopwatch.lap();
    return detections;
}

}  // namespace yolo

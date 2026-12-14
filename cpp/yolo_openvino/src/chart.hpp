// Prosty wykres slupkowy rysowany przez OpenCV.
#pragma once

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <vector>

namespace chart {

struct Bar {
    std::string label;  // podpis pod slupkiem, np. "FP32 CPU"
    double value;       // wysokosc slupka
    cv::Scalar color;
};

// Czarny napis wysrodkowany wzgledem center_x.
inline void put_centered(cv::Mat& canvas, const std::string& text, int center_x, int y, double scale, int thickness) {
    int baseline = 0;
    const int width = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, thickness, &baseline).width;
    cv::putText(canvas, text, cv::Point(center_x - width / 2, y), cv::FONT_HERSHEY_SIMPLEX, scale,
                cv::Scalar(0, 0, 0), thickness, cv::LINE_AA);
}

// Rysuje wykres slupkowy w prostokacie `area`: tytul, podpowiedz, slupki z wartosciami i podpisami.
inline void draw_bars(cv::Mat& canvas, cv::Rect area, const std::string& title, const std::string& hint,
                      const std::vector<Bar>& bars) {
    const int center = area.x + area.width / 2;
    put_centered(canvas, title, center, area.y + 30, 0.8, 2);
    put_centered(canvas, hint, center, area.y + 60, 0.6, 1);

    // Slupki stoja na osi `bottom`, a najwyzszy siega do `top`.
    const int bottom = area.br().y - 50;
    const int top = area.y + 110;
    cv::line(canvas, cv::Point(area.x + 20, bottom), cv::Point(area.br().x - 20, bottom), cv::Scalar(0, 0, 0), 2);

    double max_value = 0;
    for (const Bar& bar : bars) {
        max_value = std::max(max_value, bar.value);
    }

    const int slot = (area.width - 40) / static_cast<int>(bars.size());  // miejsce na jeden slupek
    for (size_t i = 0; i < bars.size(); ++i) {
        const int x = area.x + 20 + static_cast<int>(i) * slot;
        const int height = static_cast<int>((bottom - top) * bars[i].value / max_value);
        cv::rectangle(canvas, cv::Rect(x + slot / 6, bottom - height, slot * 2 / 3, height), bars[i].color,
                      cv::FILLED);
        put_centered(canvas, std::format("{:.1f}", bars[i].value), x + slot / 2, bottom - height - 10, 0.6, 1);
        put_centered(canvas, bars[i].label, x + slot / 2, bottom + 30, 0.6, 1);
    }
}

}  // namespace chart

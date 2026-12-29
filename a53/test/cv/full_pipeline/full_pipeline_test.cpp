// Full pipeline test: runs CV_RunPipeline() on an image exactly as it is (no fakes added).
// Prints every candidate's measurements, the result, and how long each stage takes.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/full_pipeline/full_pipeline_test.cpp \
  -o test/cv/full_pipeline/full_pipeline_test $(pkg-config --cflags --libs opencv5)

./test/cv/full_pipeline/full_pipeline_test test/cv/images/tarp_25mm_5000ft.png config/cv_narrow.yml test/cv/full_pipeline/narrow.png
./test/cv/full_pipeline/full_pipeline_test test/cv/images/tarp_8mm_5000ft.png config/cv_wide.yml test/cv/full_pipeline/wide.png
*/
// Usage: full_pipeline_test <input image> <params file> <output image>
//   Drawing: green = detected, red = rejected. The cross marks the result's center.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

// Runs `stage` and adds its time in milliseconds to `total`.
template <typename F>
static void timeStage(double& total, F stage) {
    const auto start = std::chrono::steady_clock::now();
    stage();
    total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

static void printTimings(const cv::Mat& bgr, const CVParams& params) {
    const int runs = 10;
    const char* names[] = {"BGR->HSV", "Threshold Mask", "Mask Cleaning", "Contour Extraction",
                           "Area Gate", "Color Grade", "Shape Grade", "Final Grade"};
    double ms[8] = {};
    for (int i = 0; i < runs; ++i) {
        cv::Mat hsv, mask, cleaned;
        std::vector<std::vector<cv::Point>> contours;
        std::vector<Candidate> candidates;
        timeStage(ms[0], [&] { hsv = CV_BgrToHsv(bgr); });
        timeStage(ms[1], [&] { mask = CV_ThresholdMask(hsv, params); });
        timeStage(ms[2], [&] { cleaned = CV_CleanMask(mask, params); });
        timeStage(ms[3], [&] { contours = CV_ExtractContours(cleaned); });
        timeStage(ms[4], [&] { candidates = CV_AreaGate(contours, params); });
        timeStage(ms[5], [&] { CV_ColorGrade(hsv, cleaned, candidates, params); });
        timeStage(ms[6], [&] { CV_ShapeGrade(candidates, params); });
        timeStage(ms[7], [&] { CV_FinalGrade(candidates, params); });
    }
    double total = 0;
    std::printf("\ntime per stage, average of %d runs:\n", runs);
    for (int i = 0; i < 8; ++i) {
        std::printf("  %-18s %8.2f ms\n", names[i], ms[i] / runs);
        total += ms[i] / runs;
    }
    std::printf("  %-18s %8.2f ms\n", "total", total);
}

static int run(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s <input image> <params file> <output image>\n", argv[0]);
        return 1;
    }

    const cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    const CVParams params = CV_LoadParams(argv[2]);
    std::vector<Candidate> candidates;
    const CVResult result = CV_RunPipeline(bgr, params, candidates);

    std::printf("image:  %s (%dx%d)\nparams: %s\n\n", argv[1], bgr.cols, bgr.rows, argv[2]);
    std::printf("candidates: %zu\n", candidates.size());
    if (!candidates.empty()) {
        std::printf("%15s | %8s | %6s %6s | %5s %5s %6s %7s | %5s %5s %5s\n", "centroid", "area", "avgHue",
                    "avgSat", "solid", "rect", "aspect", "corners", "color", "shape", "final");
    }

    cv::Mat drawing = bgr.clone();
    for (const Candidate& c : candidates) {
        std::printf("%7.1f %7.1f | %8.1f | %6.1f %6.1f | %5.2f %5.2f %6.2f %7d | %5.2f %5.2f %5.2f\n",
                    c.centroid.x, c.centroid.y, c.area, c.avgHue, c.avgSat, c.solid, c.rect, c.aspect,
                    c.corners, c.colorGrade, c.shapeGrade, c.finalGrade);
        const cv::Scalar color = c.finalGrade >= static_cast<float>(params.confL) ? cv::Scalar(0, 255, 0)
                                                                                 : cv::Scalar(0, 0, 255);
        cv::rectangle(drawing, c.boundingBox, color, 1);
        cv::putText(drawing, cv::format("%.2f", c.finalGrade), c.boundingBox.tl() + cv::Point(0, -5),
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, color, 1, cv::LINE_AA);
    }
    if (result.detected) {
        cv::drawMarker(drawing, cv::Point(cvRound(result.center_x), cvRound(result.center_y)),
                       cv::Scalar(0, 255, 0), cv::MARKER_CROSS, 16, 1);
    }
    std::printf("\nresult: detected = %s, confidence = %.2f, center = (%.1f, %.1f)\n",
                result.detected ? "true" : "false", result.confidence, result.center_x, result.center_y);

    printTimings(bgr, params);

    const std::filesystem::path outDir = std::filesystem::path(argv[3]).parent_path();
    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    if (!cv::imwrite(argv[3], drawing)) {
        std::fprintf(stderr, "could not write %s\n", argv[3]);
        return 1;
    }
    std::printf("\nsaved %s\n", argv[3]);
    return 0;
}

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
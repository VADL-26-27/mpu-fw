// Stage 8 test: paints two fakes on the camera image, runs all eight stages, and prints the
// result. Then it removes the best candidate and grades again, to show a frame with no target.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/final_grade/final_grade_test.cpp \
  -o test/cv/final_grade/final_grade_test $(pkg-config --cflags --libs opencv5)

./test/cv/final_grade/final_grade_test test/cv/images/tarp_8mm_5000ft.png test/cv/final_grade/result.png config/cv_wide.yml
*/
// Usage: final_grade_test <input image> <output image> [params file]
//   Without a params file, it uses the defaults in cv.hpp (narrow lens).
//   Fake 1: a circle in the target's pink (right color, wrong shape).
//   Fake 2: a faded-red square (right shape, wrong color).
//   Both are placed beside the target in tarp_25mm_5000ft.png.
//   Drawing: green = reached confL, red = rejected. The cross marks the result's center.
//   With cv_wide.yml the fakes also reach confL, because the wide settings are loose on purpose.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

static void print(const char* label, const std::vector<Candidate>& candidates, const CVResult& r) {
    std::printf("%s\n%17s | %10s %10s %10s\n", label, "centroid", "colorGrade", "shapeGrade", "finalGrade");
    for (const Candidate& c : candidates) {
        std::printf("%8.1f %8.1f | %10.2f %10.2f %10.2f\n", c.centroid.x, c.centroid.y, c.colorGrade,
                    c.shapeGrade, c.finalGrade);
    }
    std::printf("result: detected = %s, confidence = %.2f, center = (%.1f, %.1f)\n\n",
                r.detected ? "true" : "false", r.confidence, r.center_x, r.center_y);
}

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::fprintf(stderr, "usage: %s <input image> <output image> [params file]\n", argv[0]);
        return 1;
    }

    cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    // Colors are B, G, R.
    cv::circle(bgr, cv::Point(2448, 1225), 35, cv::Scalar(164, 132, 194), cv::FILLED);
    cv::rectangle(bgr, cv::Rect(2630, 1190, 60, 60), cv::Scalar(142, 133, 170), cv::FILLED);

    const CVParams params = argc == 4 ? CV_LoadParams(argv[3]) : CVParams();  // defaults if no file
    const cv::Mat hsv = CV_BgrToHsv(bgr);
    const cv::Mat mask = CV_CleanMask(CV_ThresholdMask(hsv, params), params);
    std::vector<Candidate> candidates = CV_AreaGate(CV_ExtractContours(mask), params);
    CV_ColorGrade(hsv, mask, candidates, params);
    CV_ShapeGrade(candidates, params);
    const CVResult result = CV_FinalGrade(candidates, params);

    std::printf("colorW = %.2f, shapeW = %.2f, confL = %.2f\n\n", params.colorW, params.shapeW, params.confL);
    print("With the target:", candidates, result);

    cv::Mat drawing = bgr.clone();
    for (const Candidate& c : candidates) {
        const cv::Scalar color = c.finalGrade >= params.confL ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255);
        cv::rectangle(drawing, c.boundingBox, color, 1);
        cv::putText(drawing, cv::format("%.2f", c.finalGrade), c.boundingBox.tl() + cv::Point(0, -5),
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, color, 1, cv::LINE_AA);
    }
    if (result.detected) {
        cv::drawMarker(drawing, cv::Point(cvRound(result.center_x), cvRound(result.center_y)),
                       cv::Scalar(0, 255, 0), cv::MARKER_CROSS, 16, 1);
    }

    // Same frame without its best candidate.
    if (!candidates.empty()) {
        candidates.erase(std::max_element(candidates.begin(), candidates.end(),
                                          [](const Candidate& a, const Candidate& b) {
                                              return a.finalGrade < b.finalGrade;
                                          }));
    }
    const CVResult without = CV_FinalGrade(candidates, params);
    print("Without the target:", candidates, without);

    const std::filesystem::path outDir = std::filesystem::path(argv[2]).parent_path();
    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    if (!cv::imwrite(argv[2], drawing)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("saved %s\n", argv[2]);
    return 0;
}
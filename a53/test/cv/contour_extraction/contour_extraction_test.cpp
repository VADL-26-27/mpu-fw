// Stage 4 test: runs stages 1-3, then CV_ExtractContours(). Prints each contour's point count
// and extent, and draws the outlines in green on the camera image.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/contour_extraction/contour_extraction_test.cpp \
  -o test/cv/contour_extraction/contour_extraction_test $(pkg-config --cflags --libs opencv5)

./test/cv/contour_extraction/contour_extraction_test test/cv/images/tarp_25mm_5000ft.png test/cv/contour_extraction/contours.png
*/
// Usage: contour_extraction_test <input image> <output image>
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <input image> <output image>\n", argv[0]);
        return 1;
    }

    const cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    const CVParams params;  // the defaults in cv.hpp
    const cv::Mat mask = CV_CleanMask(CV_ThresholdMask(CV_BgrToHsv(bgr), params), params);
    const std::vector<std::vector<cv::Point>> contours = CV_ExtractContours(mask);

    const std::size_t maxRows = 20;
    std::printf("contours found: %zu\n", contours.size());
    if (!contours.empty()) std::printf("%4s | %6s | %11s | %11s\n", "#", "points", "x range", "y range");
    for (std::size_t i = 0; i < std::min(contours.size(), maxRows); ++i) {
        cv::Point lo = contours[i][0], hi = contours[i][0];
        for (const cv::Point& p : contours[i]) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        }
        std::printf("%4zu | %6zu | %4d - %4d | %4d - %4d\n", i, contours[i].size(), lo.x, hi.x, lo.y, hi.y);
    }
    if (contours.size() > maxRows) std::printf("... and %zu more\n", contours.size() - maxRows);

    cv::Mat drawing = bgr.clone();
    cv::drawContours(drawing, contours, -1, cv::Scalar(0, 255, 0), 1);  // -1 draws all of them

    const std::filesystem::path outDir = std::filesystem::path(argv[2]).parent_path();
    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    if (!cv::imwrite(argv[2], drawing)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("saved %s\n", argv[2]);
    return 0;
}
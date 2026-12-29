// Stage 5 test: runs stages 1-3, adds four fake square blobs to the mask, then runs
// CV_ExtractContours() and CV_AreaGate(). Prints the candidates that passed.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/area_gate/area_gate_test.cpp \
  -o test/cv/area_gate/area_gate_test $(pkg-config --cflags --libs opencv5)

./test/cv/area_gate/area_gate_test test/cv/images/tarp_25mm_5000ft.png test/cv/area_gate/candidates.png
*/
// Usage: area_gate_test <input image> <output image>
//   Drawing: red outline = every contour, green box and dot = passed the gate.
//   The fake blobs are placed beside the target in tarp_25mm_5000ft.png.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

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
    cv::Mat mask = CV_CleanMask(CV_ThresholdMask(CV_BgrToHsv(bgr), params), params);

    // Fake blobs. A square W pixels wide has a contour area of (W - 1) * (W - 1).
    const cv::Rect fakes[] = {{2420, 1120, 10, 10},   // area 81
                              {2420, 1160, 30, 30},   // area 841
                              {2640, 1120, 44, 44},   // area 1849
                              {2640, 1190, 50, 50}};  // area 2401
    const cv::Rect frame(0, 0, mask.cols, mask.rows);
    for (const cv::Rect& fake : fakes) mask(fake & frame).setTo(255);

    const std::vector<std::vector<cv::Point>> contours = CV_ExtractContours(mask);
    const std::vector<Candidate> candidates = CV_AreaGate(contours, params);

    std::printf("areaL = %.0f\n", params.areaL);
    std::printf("contours in: %zu, candidates out: %zu\n", contours.size(), candidates.size());
    std::printf("%8s | %22s | %17s\n", "area", "box x, y, w, h", "centroid");
    for (const Candidate& c : candidates) {
        std::printf("%8.1f | %5d %5d %5d %4d | %8.1f %8.1f\n", c.area, c.boundingBox.x, c.boundingBox.y,
                    c.boundingBox.width, c.boundingBox.height, c.centroid.x, c.centroid.y);
    }

    cv::Mat drawing = bgr.clone();
    cv::drawContours(drawing, contours, -1, cv::Scalar(0, 0, 255), 1);
    for (const Candidate& c : candidates) {
        cv::rectangle(drawing, c.boundingBox, cv::Scalar(0, 255, 0), 1);
        cv::circle(drawing, cv::Point(cvRound(c.centroid.x), cvRound(c.centroid.y)), 2,
                   cv::Scalar(0, 255, 0), cv::FILLED);
    }

    const std::filesystem::path outDir = std::filesystem::path(argv[2]).parent_path();
    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    if (!cv::imwrite(argv[2], drawing)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("saved %s\n", argv[2]);
    return 0;
}
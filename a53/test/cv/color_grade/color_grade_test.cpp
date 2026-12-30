// Stage 6 test: runs stages 1-6 on the camera image with two fake blobs added, and prints
// each candidate's color grade.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/color_grade/color_grade_test.cpp \
  -o test/cv/color_grade/color_grade_test $(pkg-config --cflags --libs opencv5)

./test/cv/color_grade/color_grade_test test/cv/images/tarp_25mm_5000ft.png test/cv/color_grade/color_grade.png
*/
// Usage: color_grade_test <input image> <output image>
//   Fake 1: a faded-red square painted on the image. It is close enough to pink to pass
//           the threshold mask.
//   Fake 2: a square added to the mask only, so it is graded on the trees behind it.
//   Both are placed beside the target in tarp_25mm_5000ft.png.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <cstdio>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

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
    const cv::Rect frame(0, 0, bgr.cols, bgr.rows);

    // Fake 1, painted on the camera image: B, G, R = 142, 133, 170 is about H 173, S 55, V 170.
    bgr(cv::Rect(2420, 1190, 60, 60) & frame).setTo(cv::Scalar(142, 133, 170));

    const CVParams params = argc == 4 ? CV_LoadParams(argv[3]) : CVParams();   // defaults if no file
    const cv::Mat hsv = CV_BgrToHsv(bgr);
    cv::Mat mask = CV_CleanMask(CV_ThresholdMask(hsv, params), params);

    // Fake 2, added to the mask only.
    mask(cv::Rect(2640, 1190, 60, 60) & frame).setTo(255);

    std::vector<Candidate> candidates = CV_AreaGate(CV_ExtractContours(mask), params);
    CV_ColorGrade(hsv, mask, candidates, params);

    std::printf("target hue %.0f | hue distance: 1 at %.0f, 0 at %.0f | saturation: 0 at %.0f, 1 at %.0f\n",
                params.hueTarget, params.avgHueL, params.avgHueH, params.avgSatL, params.avgSatH);
    std::printf("%17s | %8s | %6s %6s | %10s\n", "centroid", "area", "avgHue", "avgSat", "colorGrade");
    cv::Mat drawing = bgr.clone();
    for (const Candidate& c : candidates) {
        std::printf("%8.1f %8.1f | %8.1f | %6.1f %6.1f | %10.2f\n", c.centroid.x, c.centroid.y,
                    c.area, c.avgHue, c.avgSat, c.colorGrade);
        cv::rectangle(drawing, c.boundingBox, cv::Scalar(0, 255, 0), 1);
        cv::putText(drawing, cv::format("%.2f", c.colorGrade), c.boundingBox.tl() + cv::Point(0, -5),
                    cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 255), 1, cv::LINE_AA);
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
// Stage 2 test: runs bgrToHsv() then CV_ThresholdMask(), prints pixels to check by hand,
// counts white pixels on and off the target, and saves the mask.
//
// Usage: threshold_mask_test <input image> <output image> [x y w h]
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/threshold_mask/threshold_mask_test.cpp \
  -o test/cv/threshold_mask/threshold_mask_test $(pkg-config --cflags --libs opencv5)

./test/cv/threshold_mask/threshold_mask_test test/cv/images/tarp_25mm_5000ft.png test/cv/threshold_mask/mask.png
*/
//   x y w h is a box around the target. The default fits tarp_25mm_5000ft.png.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>

int main(int argc, char** argv) {
    if (argc != 3 && argc != 7) {
        std::fprintf(stderr, "usage: %s <input image> <output image> [x y w h]\n", argv[0]);
        return 1;
    }

    const cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    cv::Rect target(2495, 1160, 98, 110);
    if (argc == 7)
        target = cv::Rect(std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5]), std::atoi(argv[6]));
    target &= cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (target.empty()) {
        std::fprintf(stderr, "the target box is outside the image\n");
        return 1;
    }

    const CVParams params;  // the defaults in cv.hpp
    const cv::Mat hsv = CV_BgrToHsv(bgr);
    const cv::Mat mask = CV_ThresholdMask(hsv, params);

    std::printf("limits: H %d-%d, S %d-%d, V %d-%d\n", params.hueL, params.hueH,
                params.satL, params.satH, params.valL, params.valH);

    // The middle of the target box, then trees, field and sky in tarp_25mm_5000ft.png.
    const cv::Point points[] = {{target.x + target.width / 2, target.y + target.height / 2},
                                {2400, 1250}, {2000, 1800}, {3000, 200}};
    std::printf("%6s %6s | %4s %4s %4s | mask\n", "x", "y", "H", "S", "V");
    for (const cv::Point& p : points) {
        if (!p.inside(cv::Rect(0, 0, hsv.cols, hsv.rows))) continue;
        const cv::Vec3b h = hsv.at<cv::Vec3b>(p);
        std::printf("%6d %6d | %4d %4d %4d | %4d\n", p.x, p.y, h[0], h[1], h[2], mask.at<uchar>(p));
    }

    const int total = cv::countNonZero(mask);
    const int onTarget = cv::countNonZero(mask(target));
    std::printf("white pixels: %d in the target box, %d elsewhere\n", onTarget, total - onTarget);

    const std::filesystem::path outDir = std::filesystem::path(argv[2]).parent_path();
    if (!outDir.empty()) std::filesystem::create_directories(outDir);
    if (!cv::imwrite(argv[2], mask)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("saved %s\n", argv[2]);
    return 0;
}
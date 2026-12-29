// Stage 3 test: runs stages 1-2, adds random specks and holes to the mask, then runs
// CV_CleanMask() and reports the mask before and after.
/*
g++ -std=c++17 -Iinclude src/cv/cv.cpp test/cv/mask_cleaning/mask_cleaning_test.cpp \
  -o test/cv/mask_cleaning/mask_cleaning_test $(pkg-config --cflags --libs opencv5)

./test/cv/mask_cleaning/mask_cleaning_test test/cv/images/tarp_25mm_5000ft.png test/cv/mask_cleaning/cleaned.png
*/
// Usage: mask_cleaning_test <input image> <output image> [x y w h]
//   x y w h is a box around the target. The default fits tarp_25mm_5000ft.png.
//   The output image's folder is created if it doesn't exist.
//   The mask before cleaning is saved next to it as <name>_before.png.
#include "cv/cv.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

// Paints `count` squares, 1 to 3 px wide, at random places inside `area`.
static void addSquares(cv::Mat& mask, const cv::Rect& area, int count, int value, cv::RNG& rng) {
    for (int i = 0; i < count; ++i) {
        const int size = rng.uniform(1, 4);
        const cv::Rect square(rng.uniform(area.x, area.x + area.width),
                              rng.uniform(area.y, area.y + area.height), size, size);
        mask(square & area).setTo(value);
    }
}

static void report(const char* label, const cv::Mat& mask, const cv::Rect& target) {
    cv::Mat labels;
    const int blobs = cv::connectedComponents(mask, labels) - 1;  // don't count the background
    const int total = cv::countNonZero(mask);
    const int onTarget = cv::countNonZero(mask(target));
    std::printf("%-15s | %9d | %9d | %5d\n", label, onTarget, total - onTarget, blobs);
}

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
    const cv::Mat mask = CV_ThresholdMask(CV_BgrToHsv(bgr), params);

    // Fixed seed, so every run gets the same noise.
    cv::RNG rng(1);
    cv::Mat noisy = mask.clone();
    addSquares(noisy, cv::Rect(0, 0, noisy.cols, noisy.rows), 2000, 255, rng);  // specks
    addSquares(noisy, target, 60, 0, rng);                                      // holes

    const cv::Mat cleaned = CV_CleanMask(noisy, params);

    std::printf("k = %d\n", params.k);
    std::printf("%-15s | %9s | %9s | %5s\n", "white pixels", "on target", "elsewhere", "blobs");
    report("original mask", mask, target);
    report("noise added", noisy, target);
    report("after cleaning", cleaned, target);

    const std::filesystem::path out(argv[2]);
    const std::filesystem::path before =
        out.parent_path() / (out.stem().string() + "_before" + out.extension().string());
    if (!out.parent_path().empty()) std::filesystem::create_directories(out.parent_path());
    if (!cv::imwrite(out.string(), cleaned) || !cv::imwrite(before.string(), noisy)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    std::printf("saved %s and %s\n", before.string().c_str(), out.string().c_str());
    return 0;
}
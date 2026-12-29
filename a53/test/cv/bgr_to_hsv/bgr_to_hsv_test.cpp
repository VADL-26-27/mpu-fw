// Stage 1 test: loads an image, runs CV_BgrToHsv() on it, and prints pixels to check by hand.
//
// Usage: bgr_to_hsv_test <input image> <output image> [x y]...
//   With no x y pairs, it prints a few default points for tarp_25mm_5000ft.png.
#include "cv/cv.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

#include <opencv2/imgcodecs.hpp>

int main(int argc, char** argv) {
    if (argc < 3 || (argc - 3) % 2 != 0) {
        std::fprintf(stderr, "usage: %s <input image> <output image> [x y]...\n", argv[0]);
        return 1;
    }

    const cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    const cv::Mat hsv = CV_BgrToHsv(bgr);

    std::vector<cv::Point> points;
    for (int i = 3; i < argc; i += 2)
        points.emplace_back(std::atoi(argv[i]), std::atoi(argv[i + 1]));
    if (points.empty())
        points = {{2544, 1215}, {2520, 1190}, {2400, 1250}, {2000, 1800}, {3000, 200}};  // tarp, tarp, trees, field, sky

    std::printf("%dx%d\n", bgr.cols, bgr.rows);
    std::printf("%6s %6s | %4s %4s %4s | %4s %4s %4s\n", "x", "y", "R", "G", "B", "H", "S", "V");
    for (const cv::Point& p : points) {
        if (!p.inside(cv::Rect(0, 0, bgr.cols, bgr.rows))) {
            std::printf("%6d %6d | outside the image\n", p.x, p.y);
            continue;
        }
        const cv::Vec3b c = bgr.at<cv::Vec3b>(p);
        const cv::Vec3b h = hsv.at<cv::Vec3b>(p);
        std::printf("%6d %6d | %4d %4d %4d | %4d %4d %4d\n",
                    p.x, p.y, c[2], c[1], c[0], h[0], h[1], h[2]);
    }

    // Saves the raw H, S, V bytes. Viewers show them as B, G, R, so the colors look wrong.
    if (!cv::imwrite(argv[2], hsv)) {
        std::fprintf(stderr, "could not write %s\n", argv[2]);
        return 1;
    }
    return 0;
}
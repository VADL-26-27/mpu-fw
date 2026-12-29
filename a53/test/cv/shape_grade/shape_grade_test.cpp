// Stage 7 test: paints three pink fakes on the camera image (a circle, a long strip and a
// flower), runs stages 1-7, and prints each candidate's shape measurements and grade.
//
// Usage: shape_grade_test <input image> <output image>
//   The fakes are about the same pink as the target in tarp_25mm_5000ft.png and placed around it.
//   The output image's folder is created if it doesn't exist.
#include "cv/cv.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <input image> <output image>\n", argv[0]);
        return 1;
    }

    cv::Mat bgr = cv::imread(argv[1], cv::IMREAD_COLOR);
    if (bgr.empty()) {
        std::fprintf(stderr, "could not read %s\n", argv[1]);
        return 1;
    }

    const cv::Scalar pink(164, 132, 194);  // B, G, R
    cv::circle(bgr, cv::Point(2448, 1225), 35, pink, cv::FILLED);
    cv::rectangle(bgr, cv::Rect(2420, 1120, 160, 18), pink, cv::FILLED);
    std::vector<cv::Point> flower;
    for (int deg = 0; deg < 360; deg += 3) {
        const double a = deg * CV_PI / 180;
        const double r = 28 + 18 * std::cos(5 * a);  // five petals
        flower.emplace_back(cvRound(2655 + r * std::cos(a)), cvRound(1215 + r * std::sin(a)));
    }
    cv::fillPoly(bgr, std::vector<std::vector<cv::Point>>{flower}, pink);

    const CVParams params;  // the defaults in cv.hpp
    const cv::Mat hsv = CV_BgrToHsv(bgr);
    const cv::Mat mask = CV_CleanMask(CV_ThresholdMask(hsv, params), params);
    const std::vector<std::vector<cv::Point>> contours = CV_ExtractContours(mask);

    std::vector<Candidate> candidates = CV_AreaGate(contours, params);
    CV_ColorGrade(hsv, mask, candidates, params);
    CV_ShapeGrade(candidates, params);

    std::printf("%17s | %7s | %5s %5s %6s %7s | %10s %10s\n", "centroid", "area", "solid", "rect",
                "aspect", "corners", "colorGrade", "shapeGrade");
    cv::Mat drawing = bgr.clone();
    cv::drawContours(drawing, contours, -1, cv::Scalar(0, 255, 0), 1);
    for (const Candidate& c : candidates) {
        std::printf("%8.1f %8.1f | %7.1f | %5.2f %5.2f %6.2f %7d | %10.2f %10.2f\n", c.centroid.x,
                    c.centroid.y, c.area, c.solid, c.rect, c.aspect, c.corners, c.colorGrade, c.shapeGrade);
        cv::putText(drawing, cv::format("%.2f", c.shapeGrade), c.boundingBox.tl() + cv::Point(0, -5),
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
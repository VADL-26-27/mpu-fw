#include "cv/cv.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include <opencv2/imgproc.hpp>
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry.hpp>  // contourArea, moments, etc. moved here in OpenCV 5
#endif

// Scores a value from 0 (at `zero`) to 1 (at `full`) on a straight line, limited to 0..1.
// `full` may be smaller than `zero` when lower is better.
static double ramp(double value, double zero, double full) {
    if (zero == full) return value >= full ? 1.0 : 0.0;
    return std::clamp((value - zero) / (full - zero), 0.0, 1.0);
}

cv::Mat CV_BgrToHsv(const cv::Mat& bgr) {
    if (bgr.empty()) {
        throw std::invalid_argument("CV_BgrToHsv: input image is empty");
    }
    if (bgr.type() != CV_8UC3) {
        throw std::invalid_argument("CV_BgrToHsv: input must be 8-bit, 3-channel (CV_8UC3)");
    }

    cv::Mat hsv;
    cv::cvtColor(bgr, hsv, cv::COLOR_BGR2HSV);
    return hsv;
}

cv::Mat CV_ThresholdMask(const cv::Mat& hsv, const CVParams& params) {
    if (hsv.empty()) {
        throw std::invalid_argument("CV_ThresholdMask: input image is empty");
    }
    if (hsv.type() != CV_8UC3) {
        throw std::invalid_argument("CV_ThresholdMask: input must be 8-bit, 3-channel (CV_8UC3)");
    }

    cv::Mat mask;
    cv::inRange(hsv,
                cv::Scalar(params.hueL, params.satL, params.valL),
                cv::Scalar(params.hueH, params.satH, params.valH),
                mask);
    return mask;
}

cv::Mat CV_CleanMask(const cv::Mat& mask, const CVParams& params) {
    if (mask.empty()) {
        throw std::invalid_argument("CV_CleanMask: input mask is empty");
    }
    if (mask.type() != CV_8UC1) {
        throw std::invalid_argument("CV_CleanMask: input must be 8-bit, 1-channel (CV_8UC1)");
    }
    if (params.k < 1 || params.k % 2 == 0) {
        throw std::invalid_argument("CV_CleanMask: k must be a positive odd number");
    }

    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(params.k, params.k));

    cv::Mat cleaned;
    cv::morphologyEx(mask, cleaned, cv::MORPH_OPEN, kernel);
    cv::morphologyEx(cleaned, cleaned, cv::MORPH_CLOSE, kernel);
    return cleaned;
}

std::vector<std::vector<cv::Point>> CV_ExtractContours(const cv::Mat& mask) {
    if (mask.empty()) {
        throw std::invalid_argument("CV_ExtractContours: input mask is empty");
    }
    if (mask.type() != CV_8UC1) {
        throw std::invalid_argument("CV_ExtractContours: input must be 8-bit, 1-channel (CV_8UC1)");
    }

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    return contours;
}

std::vector<Candidate> CV_AreaGate(const std::vector<std::vector<cv::Point>>& contours,
                                   const CVParams& params) {
    std::vector<Candidate> candidates;
    for (const std::vector<cv::Point>& contour : contours) {
        if (contour.empty()) continue;

        const double area = cv::contourArea(contour);
        if (area <= 0 || area < params.areaL) continue;

        const cv::Moments m = cv::moments(contour);

        Candidate candidate;
        candidate.area = area;
        candidate.boundingBox = cv::boundingRect(contour);
        candidate.centroid = cv::Point2d(m.m10 / m.m00, m.m01 / m.m00);
        candidate.contour = contour;
        candidates.push_back(candidate);
    }
    return candidates;
}

void CV_ColorGrade(const cv::Mat& hsv, const cv::Mat& mask, std::vector<Candidate>& candidates,
                   const CVParams& params) {
    if (hsv.type() != CV_8UC3 || mask.type() != CV_8UC1 || hsv.size() != mask.size()) {
        throw std::invalid_argument("CV_ColorGrade: needs a CV_8UC3 image and a CV_8UC1 mask of the same size");
    }
    const double totalWeight = params.avgHueW + params.avgSatW;
    if (totalWeight <= 0) {
        throw std::invalid_argument("CV_ColorGrade: weights must add up to more than 0");
    }

    for (Candidate& candidate : candidates) {
        const cv::Rect& box = candidate.boundingBox;
        const cv::Scalar avg = cv::mean(hsv(box), mask(box));

        double hueDist = std::abs(avg[0] - params.hueTarget);
        hueDist = std::min(hueDist, 180.0 - hueDist);  // hue wraps around

        const double hueScore = ramp(hueDist, params.avgHueH, params.avgHueL);  // lower is better
        const double satScore = ramp(avg[1], params.avgSatL, params.avgSatH);

        candidate.avgHue = static_cast<float>(avg[0]);
        candidate.avgSat = static_cast<float>(avg[1]);
        candidate.colorGrade = static_cast<float>(
            (params.avgHueW * hueScore + params.avgSatW * satScore) / totalWeight);
    }
}

void CV_ShapeGrade(std::vector<Candidate>& candidates, const CVParams& params) {
    const double totalWeight = params.solidW + params.rectW + params.aspectW + params.cornersW;
    if (totalWeight <= 0) {
        throw std::invalid_argument("CV_ShapeGrade: weights must add up to more than 0");
    }

    for (Candidate& candidate : candidates) {
        const std::vector<cv::Point>& contour = candidate.contour;

        // Solidity: how much of its convex hull does the blob fill?
        std::vector<cv::Point> hull;
        cv::convexHull(contour, hull);
        const double solid = candidate.area / cv::contourArea(hull);

        // Rectangularity and aspect: compare with the tightest rotated rectangle.
        const cv::RotatedRect box = cv::minAreaRect(contour);
        const double longSide = std::max(box.size.width, box.size.height);
        const double shortSide = std::min(box.size.width, box.size.height);
        const double rect = candidate.area / (longSide * shortSide);
        const double aspect = longSide / shortSide;

        // Corners: smooth out the pixel stairsteps, then count what is left.
        std::vector<cv::Point> outline;
        cv::approxPolyDP(contour, outline, params.cornerEps * cv::arcLength(contour, true), true);
        const int corners = static_cast<int>(outline.size());

        double cornerScore = 0.0;
        if (corners == 4) {
            cornerScore = 1.0;
        } else if (corners >= params.cornersL && corners <= params.cornersH) {
            cornerScore = 0.5;
        }

        double score = params.solidW * ramp(solid, params.solidL, params.solidH) +
                       params.rectW * ramp(rect, params.rectL, params.rectH) +
                       params.aspectW * ramp(aspect, params.aspectH, params.aspectL) +  // lower is better
                       params.cornersW * cornerScore;

        if (aspect >= params.aspectH) score = 0.0;  // too long to be the target

        candidate.solid = static_cast<float>(solid);
        candidate.rect = static_cast<float>(rect);
        candidate.aspect = static_cast<float>(aspect);
        candidate.corners = corners;
        candidate.shapeGrade = static_cast<float>(score / totalWeight);
    }
}

CVResult CV_FinalGrade(std::vector<Candidate>& candidates, const CVParams& params) {
    const double totalWeight = params.colorW + params.shapeW;
    if (totalWeight <= 0) {
        throw std::invalid_argument("CV_FinalGrade: weights must add up to more than 0");
    }

    const Candidate* best = nullptr;
    for (Candidate& candidate : candidates) {
        candidate.finalGrade = static_cast<float>(
            (params.colorW * candidate.colorGrade + params.shapeW * candidate.shapeGrade) / totalWeight);
        if (best == nullptr || candidate.finalGrade > best->finalGrade) best = &candidate;
    }

    CVResult result;
    if (best != nullptr) {
        result.detected = best->finalGrade >= static_cast<float>(params.confL);
        result.confidence = best->finalGrade;
        result.center_x = static_cast<float>(best->centroid.x);
        result.center_y = static_cast<float>(best->centroid.y);
    }
    return result;
}

CVParams CV_LoadParams(const std::string& path) {
    CVParams params;
    const std::map<std::string, int*> ints = {
        {"hueL", &params.hueL}, {"hueH", &params.hueH}, {"satL", &params.satL},
        {"satH", &params.satH}, {"valL", &params.valL}, {"valH", &params.valH}, {"k", &params.k},
        {"cornersL", &params.cornersL}, {"cornersH", &params.cornersH},
    };
    const std::map<std::string, double*> doubles = {
        {"areaL", &params.areaL}, {"hueTarget", &params.hueTarget}, {"avgHueL", &params.avgHueL},
        {"avgHueH", &params.avgHueH}, {"avgSatL", &params.avgSatL}, {"avgSatH", &params.avgSatH},
        {"avgHueW", &params.avgHueW}, {"avgSatW", &params.avgSatW}, {"solidL", &params.solidL},
        {"solidH", &params.solidH}, {"rectL", &params.rectL}, {"rectH", &params.rectH},
        {"aspectL", &params.aspectL}, {"aspectH", &params.aspectH},
        {"cornerEps", &params.cornerEps}, {"solidW", &params.solidW}, {"rectW", &params.rectW},
        {"aspectW", &params.aspectW}, {"cornersW", &params.cornersW}, {"colorW", &params.colorW},
        {"shapeW", &params.shapeW}, {"confL", &params.confL},
    };

    cv::FileStorage file;
    try {
        file.open(path, cv::FileStorage::READ);
    } catch (const cv::Exception& e) {
        throw std::runtime_error("CV_LoadParams: " + path + " is not valid YAML: " + e.what());
    }
    if (!file.isOpened()) {
        throw std::runtime_error("CV_LoadParams: could not open " + path);
    }

    const cv::FileNode root = file.root();
    for (cv::FileNodeIterator it = root.begin(); it != root.end(); ++it) {
        const cv::FileNode node = *it;
        const std::string name = node.name();

        const auto i = ints.find(name);
        const auto d = doubles.find(name);
        if (i == ints.end() && d == doubles.end()) {
            throw std::runtime_error("CV_LoadParams: unknown variable '" + name + "' in " + path);
        }
        if (i != ints.end()) {
            if (!node.isInt()) {
                throw std::runtime_error("CV_LoadParams: '" + name + "' must be a whole number in " + path);
            }
            *i->second = static_cast<int>(node);
        } else {
            if (!node.isInt() && !node.isReal()) {
                throw std::runtime_error("CV_LoadParams: '" + name + "' must be a number in " + path);
            }
            *d->second = static_cast<double>(node);
        }
    }
    return params;
}

CVResult CV_RunPipeline(const cv::Mat& bgr, const CVParams& params, std::vector<Candidate>& candidates) {
    const cv::Mat hsv = CV_BgrToHsv(bgr);
    const cv::Mat mask = CV_CleanMask(CV_ThresholdMask(hsv, params), params);
    candidates = CV_AreaGate(CV_ExtractContours(mask), params);
    CV_ColorGrade(hsv, mask, candidates, params);
    CV_ShapeGrade(candidates, params);
    return CV_FinalGrade(candidates, params);
}
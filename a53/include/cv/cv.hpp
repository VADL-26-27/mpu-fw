#pragma once

#include <string>
#include <vector>

#include <opencv2/core.hpp>

// Tunable variables, grouped by stage. The defaults are for the narrow (25mm) lens.
// CV_LoadParams() reads them from a file in config/.
struct CVParams {
    // Stage 2: Threshold Mask (limits are inclusive)
    int hueL = 155;  // hue: 0-179
    int hueH = 175;
    int satL = 40;   // saturation: 0-255
    int satH = 255;
    int valL = 60;   // value: 0-255
    int valH = 255;

    // Stage 3: Mask Cleaning
    int k = 5;  // kernel size in pixels: odd, 1 = no cleaning

    // Stage 5: Area Gate
    double areaL = 2000;  // smallest blob to keep, in square pixels

    // Stage 6: Color Grade (each measurement scores 0 to 1, on a straight line between limits)
    double hueTarget = 165;  // ideal average hue: 0-179
    double avgHueL = 3;      // distance from hueTarget: scores 1 at or below this
    double avgHueH = 10;     //                          scores 0 at or above this
    double avgSatL = 40;     // average saturation: scores 0 at or below this
    double avgSatH = 80;     //                     scores 1 at or above this
    double avgHueW = 0.7;    // weights
    double avgSatW = 0.3;

    // Stage 7: Shape Grade (scored the same way, except corners)
    double solidL = 0.70;     // solidity: scores 0 at or below this
    double solidH = 0.95;     //           scores 1 at or above this
    double rectL = 0.75;      // rectangularity: scores 0 at or below this (a circle is 0.79)
    double rectH = 0.92;      //                 scores 1 at or above this
    double aspectL = 2.2;     // aspect: scores 1 at or below this
    double aspectH = 3.5;     //         at or above this, the whole shapeGrade is 0
    int cornersL = 3;         // corners: 4 scores 1, others from cornersL to cornersH score 0.5,
    int cornersH = 5;         //          anything else scores 0
    double cornerEps = 0.04;  // outline smoothing before counting corners, as a fraction of perimeter
    double solidW = 1;        // weights
    double rectW = 2;
    double aspectW = 1;
    double cornersW = 1;

    // Stage 8: Final Grade
    double colorW = 0.5;  // weights
    double shapeW = 0.5;
    double confL = 0.8;   // lowest finalGrade that counts as a detection
};

// One blob that passed the area gate. The grading stages will add their fields here.
struct Candidate {
    // Stage 5: Area Gate
    double area = 0;                 // square pixels inside the contour
    cv::Rect boundingBox;            // upright box around the contour
    cv::Point2d centroid;            // average position, used for aiming
    std::vector<cv::Point> contour;  // edge points from CV_ExtractContours()

    // Stage 6: Color Grade
    float avgHue = 0;      // average hue of the blob's pixels: 0-179
    float avgSat = 0;      // average saturation: 0-255
    float colorGrade = 0;  // 0 = wrong color, 1 = target color

    // Stage 7: Shape Grade
    float solid = 0;       // area / convex hull area: 1 = no dents
    float rect = 0;        // area / tightest rotated rectangle's area: 1 = rectangle
    float aspect = 0;      // that rectangle's long side / short side: 1 = square
    int corners = 0;       // corners left after smoothing the outline
    float shapeGrade = 0;  // 0 = wrong shape, 1 = target shape

    // Stage 8: Final Grade
    float finalGrade = 0;  // weighted average of colorGrade and shapeGrade
};

// The pipeline's answer for one frame.
struct CVResult {
    bool detected = false;  // true if the best candidate reached params.confL
    float confidence = 0;   // best candidate's finalGrade, even if not detected
    float center_x = 0;     // best candidate's centroid in pixels; only use if detected
    float center_y = 0;
};

// Stage 1: BGR -> HSV
//
// Input:  8-bit, 3-channel BGR image (CV_8UC3)
// Output: 8-bit, 3-channel HSV image (CV_8UC3), same size
//           H: 0-179 (degrees / 2)
//           S: 0-255
//           V: 0-255
//
// Throws std::invalid_argument if the input is empty or not CV_8UC3.
cv::Mat CV_BgrToHsv(const cv::Mat& bgr);

// Stage 2: Threshold Mask
//
// Input:  8-bit, 3-channel HSV image (CV_8UC3) from CV_BgrToHsv()
// Output: 8-bit, 1-channel mask (CV_8UC1), same size
//           255 where H, S and V are all within their limits, 0 elsewhere
//
// Throws std::invalid_argument if the input is empty or not CV_8UC3.
cv::Mat CV_ThresholdMask(const cv::Mat& hsv, const CVParams& params);

// Stage 3: Mask Cleaning
//
// Opens the mask (removes white specks), then closes it (fills small black holes).
//
// Input:  8-bit, 1-channel mask (CV_8UC1) from CV_ThresholdMask()
// Output: cleaned mask, same type and size. The input is not changed.
//
// Throws std::invalid_argument if the input is empty or not CV_8UC1,
// or if params.k is not a positive odd number.
cv::Mat CV_CleanMask(const cv::Mat& mask, const CVParams& params);

// Stage 4: Contour Extraction
//
// Traces the outer edge of each white region. Holes inside a region are ignored.
//
// Input:  8-bit, 1-channel mask (CV_8UC1) from CV_CleanMask(). It is not changed.
// Output: one list of edge points per region, in no particular order.
//         Empty if the mask has no white pixels.
//
// Throws std::invalid_argument if the input is empty or not CV_8UC1.
std::vector<std::vector<cv::Point>> CV_ExtractContours(const cv::Mat& mask);

// Stage 5: Area Gate
//
// Drops contours smaller than params.areaL and measures the rest.
//
// Input:  contours from CV_ExtractContours()
// Output: one Candidate per contour that passed, in the same order. May be empty.
//
// Contours with zero area (single pixels and lines) are always dropped.
std::vector<Candidate> CV_AreaGate(const std::vector<std::vector<cv::Point>>& contours,
                                   const CVParams& params);

// Stage 6: Color Grade
//
// Averages the HSV pixels in each candidate and scores them against the target color.
// Fills in avgHue, avgSat and colorGrade.
//
// Input:  hsv         image from CV_BgrToHsv()
//         mask        cleaned mask from CV_CleanMask(); only its white pixels are averaged
//         candidates  from CV_AreaGate(); updated in place
//
// The average is only valid if the hue limits don't wrap past 179.
//
// Throws std::invalid_argument if hsv is not CV_8UC3, mask is not CV_8UC1, their sizes
// differ, or the weights don't add up to more than 0.
void CV_ColorGrade(const cv::Mat& hsv, const cv::Mat& mask, std::vector<Candidate>& candidates,
                   const CVParams& params);

// Stage 7: Shape Grade
//
// Measures each candidate's contour and scores how much it looks like a square seen at an angle.
// Fills in solid, rect, aspect, corners and shapeGrade.
//
// A blob with aspect >= params.aspectH is too long to be the target at any usable angle, so its
// shapeGrade is 0 no matter how well it scores on the rest.
//
// Input: candidates from CV_AreaGate(); updated in place
//
// Throws std::invalid_argument if the weights don't add up to more than 0.
void CV_ShapeGrade(std::vector<Candidate>& candidates, const CVParams& params);

// Stage 8: Final Grade
//
// Combines each candidate's color and shape grades, then picks the highest.
// Fills in finalGrade for every candidate.
//
// Input:  candidates graded by CV_ColorGrade() and CV_ShapeGrade(); updated in place
// Output: the best candidate, with detected = true if it reached params.confL.
//         All zeros and detected = false if there are no candidates.
//
// Throws std::invalid_argument if the weights don't add up to more than 0.
CVResult CV_FinalGrade(std::vector<Candidate>& candidates, const CVParams& params);

// Reads tunable variables from a YAML file, such as config/cv_narrow.yml.
// Any variable missing from the file keeps its default from CVParams.
//
// Throws std::runtime_error if the file can't be read, or if it has a name that isn't in
// CVParams (such as a typo) or a value that isn't a number (or a whole number, for an int).
CVParams CV_LoadParams(const std::string& path);

// Runs all eight stages on one frame.
//
// Input:  bgr         8-bit, 3-channel BGR image (CV_8UC3)
// Output: candidates  replaced with every blob that passed the area gate, with all of its
//                     measurements and grades, for logging
//         returns the final result; check detected before using the center
//
// Throws std::invalid_argument if the image or params are invalid (see each stage).
CVResult CV_RunPipeline(const cv::Mat& bgr, const CVParams& params, std::vector<Candidate>& candidates);
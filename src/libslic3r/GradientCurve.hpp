#pragma once

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace Slic3r {

// Native Bambu/Orca Hermite anchors. Missing tangents use the same
// Fritsch-Carlson defaults as Orca's FilamentMixer implementation.
struct GradientAnchor
{
    double                x = 0.;
    double                y = 0.5;
    std::optional<double> m_in;
    std::optional<double> m_out;

    bool operator==(const GradientAnchor& rhs) const { return x == rhs.x && y == rhs.y && m_in == rhs.m_in && m_out == rhs.m_out; }
};

struct GradientCurve
{
    std::vector<GradientAnchor> points;
    bool                        empty() const { return points.empty(); }
    bool                        operator==(const GradientCurve& rhs) const { return points == rhs.points; }
};

inline std::vector<std::string> gradient_fields(const std::string& text, char separator)
{
    std::vector<std::string> fields;
    size_t                   begin = 0;
    do {
        size_t end = text.find(separator, begin);
        fields.push_back(text.substr(begin, end == std::string::npos ? end : end - begin));
        if (end == std::string::npos)
            break;
        begin = end + 1;
    } while (true);
    return fields;
}

inline double gradient_number(const std::string& text)
{
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double value;
    if (!(input >> value) || !(input >> std::ws).eof() || !std::isfinite(value))
        throw std::invalid_argument("Invalid native gradient number: " + text);
    return value;
}

inline GradientCurve parse_gradient_curve(const std::string& text, char separator = ',')
{
    GradientCurve curve;
    if (text.empty())
        return curve;
    for (const std::string& segment : gradient_fields(text, '|')) {
        const auto fields = gradient_fields(segment, separator);
        if (fields.size() != 2 && fields.size() != 4)
            throw std::invalid_argument("Native gradient anchors require two or four fields");
        GradientAnchor point;
        point.x = std::clamp(gradient_number(fields[0]), 0., 1.);
        point.y = std::clamp(gradient_number(fields[1]), 0.1, 0.9);
        if (fields.size() == 4) {
            auto tangent = [](const std::string& field) -> std::optional<double> {
                if (field.empty() || field == "nan" || field == "NaN" || field == "NAN")
                    return std::nullopt;
                return gradient_number(field);
            };
            point.m_in  = tangent(fields[2]);
            point.m_out = tangent(fields[3]);
        }
        curve.points.push_back(point);
        if (curve.points.size() > 1024)
            throw std::invalid_argument("Native gradient has too many anchors");
    }
    if (curve.points.size() < 2)
        throw std::invalid_argument("Native gradient requires at least two anchors");
    std::sort(curve.points.begin(), curve.points.end(), [](const auto& a, const auto& b) { return a.x < b.x; });
    for (size_t i = 1; i < curve.points.size(); ++i)
        if (curve.points[i - 1].x == curve.points[i].x)
            throw std::invalid_argument("Native gradient anchor heights must be distinct");
    return curve;
}

inline std::string serialize_gradient_curve(const GradientCurve& curve, char separator = ',')
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(17);
    bool first = true;
    for (const auto& point : curve.points) {
        if (!first)
            output << '|';
        first = false;
        output << point.x << separator << point.y;
        if (point.m_in || point.m_out) {
            output << separator;
            if (point.m_in)
                output << *point.m_in;
            output << separator;
            if (point.m_out)
                output << *point.m_out;
        }
    }
    return output.str();
}

inline double sample_gradient_curve(const GradientCurve& curve, double t)
{
    const auto& points = curve.points;
    if (points.size() < 2)
        throw std::invalid_argument("Cannot sample an empty native gradient");
    if (!std::isfinite(t))
        throw std::invalid_argument("Native gradient progress must be finite");
    if (t <= points.front().x)
        return points.front().y;
    if (t >= points.back().x)
        return points.back().y;
    std::vector<double> secants(points.size() - 1), slopes(points.size());
    for (size_t i = 0; i < secants.size(); ++i)
        secants[i] = (points[i + 1].y - points[i].y) / std::max(1e-12, points[i + 1].x - points[i].x);
    slopes.front() = secants.front();
    slopes.back()  = secants.back();
    for (size_t i = 1; i + 1 < points.size(); ++i)
        slopes[i] = 0.5 * (secants[i - 1] + secants[i]);
    for (size_t i = 0; i < secants.size(); ++i) {
        if (secants[i] == 0.) {
            slopes[i] = slopes[i + 1] = 0.;
        } else {
            const double a = slopes[i] / secants[i], b = slopes[i + 1] / secants[i];
            const double magnitude = a * a + b * b;
            if (magnitude > 9.) {
                const double scale = 3. / std::sqrt(magnitude);
                slopes[i]          = scale * a * secants[i];
                slopes[i + 1]      = scale * b * secants[i];
            }
        }
    }
    for (size_t i = 1; i < points.size(); ++i) {
        if (t > points[i].x)
            continue;
        const auto&  a = points[i - 1];
        const auto&  b = points[i];
        const double h = std::max(1e-12, b.x - a.x), u = (t - a.x) / h, u2 = u * u, u3 = u2 * u;
        const double value = (2 * u3 - 3 * u2 + 1) * a.y + (u3 - 2 * u2 + u) * h * a.m_out.value_or(slopes[i - 1]) +
                             (-2 * u3 + 3 * u2) * b.y + (u3 - u2) * h * b.m_in.value_or(slopes[i]);
        if (!std::isfinite(value))
            throw std::invalid_argument("Native gradient tangent arithmetic overflow");
        return std::clamp(value, 0.1, 0.9);
    }
    return points.back().y;
}

} // namespace Slic3r

#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace edge_blend {
enum class Curve { Linear, Cosine };
struct Viewport { std::int64_t x, width, height, left, right; };
inline std::vector<Viewport> horizontal(int count, int width, int height, int overlap) {
    if (count < 1 || count > 64 || width < 1 || height < 1 ||
        overlap < 0 || overlap >= width || (count > 2 && 2LL*overlap > width))
        throw std::invalid_argument("Invalid projector layout");
    std::vector<Viewport> result;
    for (int i=0;i<count;++i)
        result.push_back({std::int64_t(i)*(width-overlap),width,height,
                          i ? overlap : 0,i+1<count ? overlap : 0});
    return result;
}
// Complementary weights in linear light. Gamma is applied only at output encoding.
inline double ramp(double t, Curve curve) {
    t=std::clamp(t,0.0,1.0);
    return curve==Curve::Cosine ? (1-std::cos(3.14159265358979323846*t))*0.5 : t;
}
inline double weight(double x, const Viewport& v, Curve curve=Curve::Cosine) {
    if (x<0 || x>=v.width) return 0;
    double w=1;
    if (v.left>0) w*=ramp(x/v.left,curve);
    if (v.right>0) w*=ramp((v.width-x)/v.right,curve);
    return w;
}
inline double encode(double linear, double gamma) {
    if (!std::isfinite(gamma) || gamma<=0) throw std::invalid_argument("Invalid gamma");
    return std::pow(std::clamp(linear,0.0,1.0),1/gamma);
}
}

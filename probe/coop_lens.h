#pragma once

#include <algorithm>
#include <cmath>

// With one half above the other, each shows only the middle of a picture that was drawn for the whole window, and as
// much again is drawn above and below it for nothing. The squeezed lens looks at just that middle and spreads it over
// the whole picture, so every line on the screen is made of two that were drawn. No engine calls in here: those are in
// coop_split_lens.inl.
namespace coop_lens {

inline constexpr float kMost = 2.0f; // The halves show half the height.

// The upright angle that sees 1 / `squeeze` of the height.
inline float narrower(float fovDegrees, float squeeze) {
    if (!(squeeze > 1.0f) || !std::isfinite(fovDegrees)) return fovDegrees;
    constexpr float kDegrees = 57.2957795f;
    return 2.0f * std::atan(std::tan(fovDegrees * 0.5f / kDegrees) / squeeze) * kDegrees;
}
// Where a height in the usual picture is in the squeezed one, and back.
constexpr float into(float y, float squeeze) { return 0.5f + (y - 0.5f) * squeeze; }
constexpr float out_of(float y, float squeeze) { return 0.5f + (y - 0.5f) / squeeze; }

// The lens as the game notes it down for a frame.
struct Lens {
    float nearPlane = 0.0f, farPlane = 0.0f, fov = 0.0f, aspect = 0.0f;
    bool sane() const { return fov > 1.0f && fov < 170.0f && aspect > 0.5f && aspect < 8.0f; }
    // Whether this is what the squeezed lens has to look like when it is `plain` without.
    bool squeezed_from(const Lens& plain, float squeeze) const {
        return sane() && std::fabs(aspect / (plain.aspect * squeeze) - 1.0f) < 0.01f && std::fabs(fov - narrower(plain.fov, squeeze)) < 0.1f;
    }
};

// How much a picture was squeezed, from its lens (1 / tan of half the view upwards and across) and the window's shape.
inline float measured(double sx, double sy, float aspect) {
    if (!(sx > 0.0) || !(sy > 0.0) || !(aspect > 0.0f)) return 1.0f;
    const float k = static_cast<float>(sy / sx) / aspect;
    return !(k > 1.03f) ? 1.0f : std::min(k, 4.0f);
}

// Whether what lights the picture sees it through the same lens as what draws it. When not, light and shadows would lie
// beside their things.
class Follows {
public:
    enum class Verdict { Unknown, Yes, No };
    Verdict note(float record, float light) {
        if (!(record > 1.03f)) return verdict_;
        const bool same = std::fabs(light / record - 1.0f) < 0.05f;
        same ? ++same_ : ++off_;
        if (verdict_ == Verdict::Unknown && same_ + off_ >= 40) verdict_ = same_ >= off_ ? Verdict::Yes : Verdict::No;
        return verdict_;
    }
    void clear() { *this = {}; }

private:
    int same_ = 0, off_ = 0;
    Verdict verdict_ = Verdict::Unknown;
};

} // namespace coop_lens

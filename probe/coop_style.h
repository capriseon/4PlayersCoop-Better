#pragma once

#include <shvi/ui.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// One look for everything the mod draws: dark violet glass, a sunset from pink to orange, white words.
namespace coop_style {

using shvi::ui::Align;
using shvi::ui::Color;
using shvi::ui::DrawCmd;
using shvi::ui::DrawList;
namespace font = shvi::ui::font;

inline constexpr Color glass{16, 12, 26, 205}, glassTop{38, 22, 48, 214}, line{255, 255, 255, 26};
inline constexpr Color pink{255, 84, 140, 255}, orange{255, 158, 84, 255}, white{246, 244, 250, 255}, soft{190, 184, 204, 255};
inline constexpr Color good{122, 232, 172, 255}, bad{255, 92, 88, 255}, blue{104, 214, 255, 255};
inline constexpr float kAspect = 16.0f / 9.0f, kLine = 0.06f; // Height of a line of scale 1.

inline Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const auto part = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x + (y - x) * t)); };
    return {part(a.r, b.r), part(a.g, b.g), part(a.b, b.b), part(a.a, b.a)};
}
inline Color faded(Color c, float strength) {
    c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * std::clamp(strength, 0.0f, 1.0f));
    return c;
}
inline float width_of(const std::string& words, float scale, int face) { return shvi::ui::TextWidth(words, scale, face, shvi::ui::Style{}); }

struct Painter {
    DrawList& out;
    float strength = 1.0f; // Of everything drawn.

    void rect(float x, float y, float w, float h, Color c) const {
        if (w > 0.0f && h > 0.0f) out.push_back({DrawCmd::Rect, x, y, w, h, faded(c, strength), {}});
    }
    // `middle` is the height of the words' middle.
    void words(std::string text, float x, float middle, float scale, Color c, int face = font::Regular, Align align = Align::Left) const {
        out.push_back({DrawCmd::Text, x, middle - scale * kLine * 0.5f, 0, 0, faded(c, strength), std::move(text), scale, face, align});
    }
    // Words over the bare picture of the game.
    void shadowed(const std::string& text, float x, float middle, float scale, Color c, int face = font::Bold, Align align = Align::Center) const {
        words(text, x + 0.0008f, middle + 0.0014f, scale, {0, 0, 0, static_cast<std::uint8_t>(c.a * 3 / 5)}, face, align);
        words(text, x, middle, scale, c, face, align);
    }
    // Round corners out of strips. `slices` per corner.
    void round(float x, float y, float w, float h, float radius, Color top, Color bottom, int slices = 5) const {
        radius = std::min({radius, h * 0.5f, w * 0.5f * kAspect});
        const float step = radius / static_cast<float>(slices);
        for (int i = 0; i < slices; ++i) {
            const float d = 1.0f - (static_cast<float>(i) + 0.5f) / static_cast<float>(slices);
            const float inset = radius * (1.0f - std::sqrt(1.0f - d * d)) / kAspect;
            rect(x + inset, y + static_cast<float>(i) * step, w - 2.0f * inset, step, top);
            rect(x + inset, y + h - static_cast<float>(i + 1) * step, w - 2.0f * inset, step, bottom);
        }
        const float inner = h - 2.0f * radius;
        const int bands = top == bottom ? 1 : std::clamp(static_cast<int>(inner / 0.012f), 1, 24);
        for (int i = 0; i < bands; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(bands);
            rect(x, y + radius + inner * a, w, inner / static_cast<float>(bands), mix(top, bottom, a + 0.5f / static_cast<float>(bands)));
        }
    }
    void round(float x, float y, float w, float h, float radius, Color c, int slices = 5) const { round(x, y, w, h, radius, c, c, slices); }
    // From left to right.
    void sunset(float x, float y, float w, float h, Color from, Color to, int bands = 24) const {
        const float step = w / static_cast<float>(bands);
        for (int i = 0; i < bands; ++i) rect(x + step * static_cast<float>(i), y, step, h, mix(from, to, (static_cast<float>(i) + 0.5f) / static_cast<float>(bands)));
    }
    float key(const std::string& name, float x, float middle, float scale = 0.24f) const { // Returns its width.
        const float h = scale * kLine * 1.45f, w = std::max(h / kAspect, width_of(name, scale, font::Bold) + 0.010f);
        round(x, middle - h * 0.5f, w, h, 0.005f, {250, 248, 255, 236}, {214, 208, 226, 236}, 3);
        words(name, x + w * 0.5f, middle, scale, {28, 20, 40, 255}, font::Bold, Align::Center);
        return w;
    }
    void toggle(float right, float middle, bool on) const {
        constexpr float h = 0.0190f, w = 0.0225f, knob = 0.0130f;
        round(right - w, middle - h * 0.5f, w, h, h * 0.5f, on ? Color{255, 112, 122, 255} : Color{70, 63, 85, 235}, 4);
        const float kw = knob / kAspect, gap = (h - knob) * 0.5f;
        round(on ? right - gap / kAspect - kw : right - w + gap / kAspect, middle - knob * 0.5f, kw, knob, knob * 0.5f, white, 3);
    }
    // A small box with words. "E: rob" and the like get a key.
    void pill(const std::string& text, float centre, float middle, float scale, Color accent) const {
        std::string name, rest = text;
        if (const auto colon = text.find(": "); colon != std::string::npos && colon <= 11 && colon > 0) {
            name = text.substr(0, colon);
            rest = text.substr(colon + 2);
            if (!rest.empty() && rest[0] >= 'a' && rest[0] <= 'z') rest[0] = static_cast<char>(rest[0] - 'a' + 'A');
        }
        const float h = scale * kLine * 1.65f, wide = width_of(rest, scale, font::Regular);
        const float keyWide = name.empty() ? 0.0f : std::max(scale * 0.86f * kLine * 1.45f / kAspect, width_of(name, scale * 0.86f, font::Bold) + 0.010f) + 0.006f;
        const float w = wide + keyWide + 0.022f, x = centre - w * 0.5f;
        round(x, middle - h * 0.5f, w, h, 0.007f, glassTop, glass, 3);
        rect(x + 0.0035f, middle - h * 0.26f, 0.0014f, h * 0.52f, accent);
        if (!name.empty()) key(name, x + 0.0095f, middle, scale * 0.86f);
        words(rest, x + 0.0110f + keyWide, middle, scale, white);
    }
};

// Cut into lines that fit.
inline std::vector<std::string> wrap(const std::string& text, float wide, float scale, int face, std::size_t most) {
    std::vector<std::string> lines;
    std::string now;
    for (std::size_t i = 0; i <= text.size();) {
        const auto end = std::min(text.find(' ', i), text.size());
        const std::string word = text.substr(i, end - i), longer = now.empty() ? word : now + " " + word;
        if (!now.empty() && width_of(longer, scale, face) > wide) {
            if (lines.size() + 1 == most) { // The rest does not fit.
                lines.push_back(shvi::ui::FitText(now + " " + text.substr(i), wide, scale, face, shvi::ui::Style{}));
                return lines;
            }
            lines.push_back(std::exchange(now, word));
        } else {
            now = longer;
        }
        i = end + 1;
    }
    if (!now.empty()) lines.push_back(now);
    return lines;
}

} // namespace coop_style

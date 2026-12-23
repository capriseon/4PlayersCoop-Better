#pragma once
// P1 and P2 next to each other, in numbers: how long the same thing takes each of them, and what the picture does
// meanwhile. P2 is steered by the mod and P1 by the game, so P1's numbers are what P2's have to become. For the log
// only, and no engine calls.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop_side {

struct Now { // One player in one frame.
    std::uint64_t ms = 0;
    bool move = false, sprint = false, aim = false, fire = false; // What he presses.
    bool aiming = false, reloading = false;                       // What the game says he does.
    std::uint32_t weapon = 0;
    int shots = 0;                                                // Counts up.
    float x = 0.0f, y = 0.0f, z = 0.0f, speed = 0.0f, heading = 0.0f; // Radians.
    float camX = 0.0f, camY = 0.0f, camZ = 0.0f, yaw = 0.0f, pitch = 0.0f, fov = 0.0f;
};

struct Mean {
    double sum = 0.0;
    int count = 0;
    void add(double v) {
        if (std::isfinite(v)) sum += v, ++count;
    }
    double value() const { return count ? sum / count : 0.0; }
};

class Recorder {
public:
    static constexpr int kSteps = 9;
    static constexpr std::uint64_t kStepMs = 75; // The curves: 0 to 600 ms.
    enum Curve { AimIn, AimOut, Shot, Curves };

    void frame(const Now& n) {
        const auto was = last_;
        const bool first = !known_ || n.ms < was.ms || n.ms - was.ms > 400;
        last_ = n, known_ = true;
        if (first) {
            start_ = stop_ = aim_ = reload_ = 0;
            for (auto& c : curves_) c.sinceMs = 0;
            return;
        }
        const float dt = static_cast<float>(n.ms - was.ms) / 1000.0f;
        if (dt <= 0.0f) return;
        // Off the mark and back to a stand.
        if (n.move && !was.move && was.speed < 0.3f) start_ = n.ms, moved_ = quick_ = false;
        if (start_ && !n.move) start_ = 0;
        if (start_ && !moved_ && n.speed > 0.4f) moved_ = true, startsMoving.add(static_cast<double>(n.ms - start_));
        if (start_ && !quick_ && n.speed > 2.0f) quick_ = true, startsRunning.add(static_cast<double>(n.ms - start_)), start_ = 0;
        if (!n.move && was.move && was.speed > 1.2f) stop_ = n.ms, stopX_ = n.x, stopY_ = n.y;
        if (stop_ && n.move) stop_ = 0;
        if (stop_ && n.speed < 0.25f) stops.add(static_cast<double>(n.ms - stop_)), slides.add(std::hypot(n.x - stopX_, n.y - stopY_)), stop_ = 0;
        if (n.move && !n.aiming && n.speed > 0.8f) {
            (n.sprint ? sprints : runs).add(n.speed);
            (n.sprint ? fastest : fastestRun) = std::max(n.sprint ? fastest : fastestRun, n.speed);
        }
        if (n.move && n.aiming && n.speed > 0.3f) aimWalks.add(n.speed);
        const float turn = std::fabs(std::remainder(n.heading - was.heading, 6.2831853f)) / dt * 57.29578f;
        if (n.speed > 0.8f && turn > 60.0f && turn < 2000.0f) turns.add(turn), hardest = std::max(hardest, turn);
        // Aiming.
        if (n.aim && !was.aim) aim_ = n.ms, begin(AimIn, n);
        if (aim_ && !n.aim) aim_ = 0;
        if (aim_ && n.aiming) aims.add(static_cast<double>(n.ms - aim_)), aim_ = 0;
        if (!n.aim && was.aim) begin(AimOut, n);
        // Shots.
        if (n.shots > was.shots) {
            if (shotMs_ && n.fire && n.ms - shotMs_ < 1500) between.add(static_cast<double>(n.ms - shotMs_));
            if (n.fire && pressMs_) triggers.add(static_cast<double>(n.ms - pressMs_)), pressMs_ = 0;
            if (!shotMs_ || n.ms - shotMs_ > 500) begin(Shot, was, n.ms);
            else curves_[Shot].sinceMs = 0; // The next one came too soon to see how the last one ended.
            shotMs_ = n.ms;
        }
        if (n.fire && !was.fire && n.aiming) pressMs_ = n.ms;
        if (!n.fire) pressMs_ = 0;
        if (n.reloading && !was.reloading) reload_ = n.ms;
        if (reload_ && !n.reloading) reloads.add(static_cast<double>(n.ms - reload_)), reload_ = 0;
        for (int c = 0; c < Curves; ++c) follow(static_cast<Curve>(c), n);
    }

    int events() const { return startsMoving.count + stops.count + aims.count + between.count + triggers.count + reloads.count + curves_[AimIn].count + curves_[Shot].count; }

    // Lines for the log, each after `name`.
    template <typename Say>
    void tell(const char* name, const Say& say) const {
        char line[400];
        std::snprintf(line, sizeof(line), "%s moves: off the mark %.0f ms, running after %.0f ms (%d), stands after %.0f ms and %.2f m (%d), runs %.2f m/s, at most %.2f, sprints %.2f, at most %.2f, turns %.0f deg/s, at most %.0f", name,
                      startsMoving.value(), startsRunning.value(), startsMoving.count, stops.value(), slides.value(), stops.count, runs.value(), fastestRun, sprints.value(), fastest, turns.value(), hardest);
        say(line);
        std::snprintf(line, sizeof(line), "%s aims and shoots: aiming after %.0f ms (%d), walks %.2f m/s meanwhile, first shot %.0f ms after the trigger (%d), %.0f ms from shot to shot (%d), reloads for %.0f ms (%d)", name, aims.value(), aims.count,
                      aimWalks.value(), triggers.value(), triggers.count, between.value(), between.count, reloads.value(), reloads.count);
        say(line);
        static constexpr const char* what[]{"camera while the aim comes up", "camera while the aim goes down", "camera after a shot"};
        for (int c = 0; c < Curves; ++c) {
            const auto& curve = curves_[c];
            if (!curve.count) continue;
            std::string out = std::string(name) + " " + what[c] + " (" + std::to_string(curve.count) + ", every 75 ms):";
            const auto list = [&](const char* label, const std::array<Mean, kSteps>& row, const char* format) {
                out += label;
                for (const auto& m : row) {
                    char one[24];
                    std::snprintf(one, sizeof(one), format, m.value());
                    out += one;
                }
            };
            if (c == Shot) {
                list(" up", curve.pitch, " %.2f"), list(" side", curve.yaw, " %.2f"), list(" lens", curve.fov, " %.1f");
            } else {
                list(" lens", curve.fov, " %.1f"), list(" away", curve.away, " %.2f"), list(" to the side", curve.side, " %.2f"), list(" above", curve.above, " %.2f");
            }
            say(out.c_str());
        }
    }

    Mean startsMoving, startsRunning, stops, slides, runs, sprints, aimWalks, turns, aims, triggers, between, reloads;
    float fastest = 0.0f, fastestRun = 0.0f, hardest = 0.0f;
    struct Path {
        std::uint64_t sinceMs = 0;
        int next = 0, count = 0;
        float yaw0 = 0.0f, pitch0 = 0.0f;
        std::array<Mean, kSteps> yaw{}, pitch{}, fov{}, away{}, side{}, above{};
    };
    const Path& path(Curve c) const { return curves_[c]; }

private:
    void begin(Curve which, const Now& n, std::uint64_t ms = 0) {
        auto& c = curves_[which];
        c.sinceMs = ms ? ms : n.ms, c.next = 0, c.yaw0 = n.yaw, c.pitch0 = n.pitch;
    }
    void follow(Curve which, const Now& n) {
        auto& c = curves_[which];
        if (!c.sinceMs) return;
        // Whoever changes his mind halfway tells nothing about the rest.
        if ((which == AimIn && !n.aim) || (which == AimOut && n.aim)) {
            c.sinceMs = 0;
            return;
        }
        while (c.next < kSteps && n.ms >= c.sinceMs + kStepMs * static_cast<std::uint64_t>(c.next)) {
            const auto i = static_cast<std::size_t>(c.next++);
            c.yaw[i].add(std::remainder(n.yaw - c.yaw0, 6.2831853f) * 57.29578f), c.pitch[i].add((n.pitch - c.pitch0) * 57.29578f), c.fov[i].add(n.fov);
            const float dx = n.x - n.camX, dy = n.y - n.camY, fx = -std::sin(n.yaw), fy = std::cos(n.yaw);
            c.away[i].add(dx * fx + dy * fy), c.side[i].add(-(dx * fy - dy * fx)), c.above[i].add(n.camZ - n.z);
        }
        if (c.next >= kSteps) ++c.count, c.sinceMs = 0;
    }

    Now last_{};
    bool known_ = false, moved_ = false, quick_ = false;
    std::uint64_t start_ = 0, stop_ = 0, aim_ = 0, reload_ = 0, shotMs_ = 0, pressMs_ = 0;
    float stopX_ = 0.0f, stopY_ = 0.0f;
    std::array<Path, Curves> curves_{};
};

} // namespace coop_side

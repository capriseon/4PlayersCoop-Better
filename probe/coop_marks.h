#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// People the team has marked, shown to everyone with whether they have noticed the team.
namespace coop_marks {

struct Mark {
    std::uint64_t lo = 0, hi = 0;
    int number = 0;
    bool alert = false;
};

class Board {
public:
    enum class Change { Added, Removed, Full };
    static constexpr std::size_t kMax = 9;
    static constexpr std::uint64_t kCheckMs = 200;

    // Marks someone, or takes an existing mark away.
    Change toggle(std::uint64_t lo, std::uint64_t hi) {
        const auto same = [&](const Mark& mark) { return mark.lo == lo && mark.hi == hi; };
        if (const auto it = std::find_if(marks_.begin(), marks_.end(), same); it != marks_.end()) {
            marks_.erase(it);
            return Change::Removed;
        }
        if (marks_.size() >= kMax) return Change::Full;
        int number = 1; // The lowest free number, so everyone keeps theirs.
        while (std::any_of(marks_.begin(), marks_.end(), [&](const Mark& mark) { return mark.number == number; })) ++number;
        marks_.push_back({lo, hi, number, false});
        return Change::Added;
    }

    // check(mark) refreshes a mark and returns false once the person is dead or gone.
    template <typename Check>
    void update(std::uint64_t now, Check check) {
        if (now < nextMs_) return;
        nextMs_ = now + kCheckMs;
        marks_.erase(std::remove_if(marks_.begin(), marks_.end(), [&](Mark& mark) { return !check(mark); }), marks_.end());
    }

    void clear() { marks_.clear(); }
    const std::vector<Mark>& marks() const { return marks_; }
    int alerted() const {
        return static_cast<int>(std::count_if(marks_.begin(), marks_.end(), [](const Mark& mark) { return mark.alert; }));
    }

private:
    std::vector<Mark> marks_;
    std::uint64_t nextMs_ = 0;
};

// One button with two uses: a tap, or a hold.
struct TapOrHold {
    enum class Result { None, Tap, Hold };
    std::uint64_t sinceMs = 0;
    bool held = false;

    void reset() { *this = {}; }
    Result update(bool down, std::uint64_t now, std::uint64_t holdMs) {
        if (!down) {
            const bool tap = sinceMs && !held;
            reset();
            return tap ? Result::Tap : Result::None;
        }
        if (!sinceMs) sinceMs = now;
        if (held || now - sinceMs < holdMs) return Result::None;
        held = true;
        return Result::Hold;
    }
};

} // namespace coop_marks

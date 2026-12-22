#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// Watching what the game does, for the log. No engine calls.
namespace coop_study {

// Which of the game's own actions somebody is busy with, looked at over a moment. `active(number)` asks the game.
class ActionWatch {
public:
    static constexpr int kMost = 640, kEach = 160, kRounds = 24;
    bool running() const { return left_ > 0; }
    void start() { *this = {}, left_ = kRounds; }
    template <typename Active>
    bool look(const Active& active) { // True when the moment is over.
        if (left_ <= 0) return false;
        for (int i = 0; i < kEach; ++i, next_ = (next_ + 1) % kMost)
            if (active(next_)) ++times_[static_cast<std::size_t>(next_)];
        return --left_ == 0;
    }
    std::string words() const {
        std::string out;
        for (int i = 0; i < kMost; ++i)
            if (times_[static_cast<std::size_t>(i)]) out += " " + std::to_string(i) + "x" + std::to_string(times_[static_cast<std::size_t>(i)]);
        return out.empty() ? " none" : out;
    }

private:
    std::array<std::uint8_t, kMost> times_{};
    int next_ = 0, left_ = 0;
};

} // namespace coop_study

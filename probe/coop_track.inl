// The engine side of coop_track.h. Included by story_probe.cpp, inside its unnamed namespace, after coop_house.inl.
class Tracks {
public:
    FirstSteps steps;
    bool blips = false;

    void load(const std::filesystem::path& ini) { steps.load(ini, {"track_blip"}); }
    void order(std::size_t what) { order_ = what; }
    struct Frame {
        std::array<Vec3, 2> at;
        bool p2 = false, down = false;            // P2 is there. One of them is down.
        bool mark = false, save = false;          // P2's keys, while a track is made.
        bool counts = false, go = false, trialActive = false;
        std::uint64_t now = 0;
    };
    bool recording() const { return recording_; }
    // At the start of a track the countdown is for that.
    bool waits() const { return waits_; }

    template <typename Begin>
    void update(bool on, const Frame& f, House& house, const Begin& begin) {
        on_ = on;
        now_ = f.now;
        if (!on) {
            recording_ = false;
            run_.stop();
            blip_.remove();
            return;
        }
        auto& library = house.book.tracks;
        obey(f, house);
        if (recording_) record(f, house);
        const std::array<coop_track::Gate, 2> at{{{f.at[0].x, f.at[0].y, f.at[0].z}, {f.at[1].x, f.at[1].y, f.at[1].z}}};
        std::array<bool, 2> there{};
        for (std::size_t i = 0; i < 2; ++i) there[i] = finite(f.at[i]) && (i == 0 || f.p2) && run_.at_start(at[i].x, at[i].y, at[i].z);
        waits_ = there[0] || there[1];
        if (f.go && run_.go(there, f.now)) {
            char line[120];
            std::snprintf(line, sizeof(line), "story_probe: race on track %zu, P1 in %d, P2 in %d", number_ + 1, there[0], there[1]);
            shvi::api()->log(line);
        }
        if (run_.state == coop_track::Run::State::Running) race(at, f.now, house, library);
        // P1 has no compass, so the map shows his next gate.
        const auto goal = target(0);
        if (goal && blips && steps.ready("track_blip", f.trialActive, begin)) {
            if (!same_place(blip_.at, *goal)) blip_.nextMs = std::min(blip_.nextMs, f.now); // Not only every other second.
            blip_.keep(*goal, f.now);
        } else if (!goal) {
            blip_.remove();
        }
    }

    coop_track::Shown shown(const House& house) const {
        coop_track::Shown s;
        s.on = on_, s.recording = recording_, s.racing = run_.state != coop_track::Run::State::Off, s.gates = made_.gates.size();
        const auto& all = house.book.tracks.tracks;
        for (std::size_t i = 0; i < all.size(); ++i) s.tracks.push_back({coop_track::describe(all[i], i), coop_track::best_times(all[i])});
        return s;
    }

    // --- Drawing --------------------------------------------------------------------------------------------------
    void draw_world(shvi::ui::DrawList& out, std::size_t who, Vec3 from, bool aiming) const {
        const auto goal = target(who);
        if (!goal || !finite(from)) return;
        const float d = std::sqrt(dist_sq(*goal, from));
        if (d > 8.0f) House::sign(out, *goal, name(who), d, coop_style::blue, aiming);
    }
    template <typename Add>
    void compass(const Add& add) const {
        if (const auto goal = target(1)) add(*goal, coop_style::blue, name(1));
    }
    void draw(shvi::ui::DrawList& out, const coop_split::Rect& place, std::size_t who, const std::string& markKey, const std::string& saveKey) const {
        namespace look = coop_style;
        std::string first, second;
        using State = coop_track::Run::State;
        if (recording_) {
            first = "New track: " + std::to_string(made_.gates.size()) + (made_.gates.size() == 1 ? " gate" : " gates");
            second = who ? markKey + " puts a gate where you are. " + saveKey + " saves it" : "P2 puts the gates where you drive";
        } else if (run_.state == State::Ready) {
            first = coop_track::describe(run_.track, number_);
            second = waits_ ? "P2: " + saveKey + " starts the countdown" : "Go to the start, both of you";
        } else if (run_.state == State::Running && run_.in[who]) {
            const int took = run_.took[who];
            first = coop_track::clock(took ? took : run_.time(now_));
            if (!took) first += "   Gate " + std::to_string(run_.next[who]) + " of " + std::to_string(run_.track.gates.size() - 1);
            second = took ? "You are there" : before_[who] ? "Your best: " + coop_track::clock(before_[who]) : "Your first time here";
        } else {
            return;
        }
        const look::Painter paint{out};
        const float wide = std::max(look::width_of(first, 0.27f, look::font::Bold), look::width_of(second, 0.23f, look::font::Regular)) + 0.016f, x = place.x + 0.014f, y = place.y + 0.112f;
        paint.round(x, y, wide, 0.045f, 0.007f, look::glassTop, look::glass, 3);
        paint.rect(x + 0.0030f, y + 0.009f, 0.0014f, 0.027f, look::blue);
        paint.words(first, x + 0.0085f, y + 0.0140f, 0.27f, look::white, look::font::Bold);
        paint.words(second, x + 0.0085f, y + 0.0315f, 0.23f, look::soft);
    }

private:
    static bool same_place(Vec3 a, Vec3 b) { return dist_sq(a, b) < 1.0f; }
    std::optional<Vec3> target(std::size_t who) const {
        using State = coop_track::Run::State;
        const auto at = [](const coop_track::Gate& g) { return Vec3{g.x, g.y, g.z}; };
        if (recording_) return made_.gates.empty() ? std::nullopt : std::optional<Vec3>(at(made_.gates.back()));
        if (run_.state == State::Ready) return at(run_.track.gates[0]);
        if (run_.state == State::Running && run_.in[who] && !run_.took[who]) return at(run_.track.gates[run_.next[who]]);
        return {};
    }
    std::string name(std::size_t who) const {
        using State = coop_track::Run::State;
        if (recording_) return "Gate " + std::to_string(made_.gates.size());
        if (run_.state == State::Ready) return "Start";
        return run_.next[who] + 1 == run_.track.gates.size() ? "Finish" : "Gate " + std::to_string(run_.next[who]);
    }

    void obey(const Frame& f, House& house) {
        const auto what = std::exchange(order_, 0);
        if (!what) return;
        using coop_track::Order;
        auto& all = house.book.tracks.tracks;
        const auto o = static_cast<Order>(what % coop_track::kPerTrack);
        const std::size_t number = what / coop_track::kPerTrack ? what / coop_track::kPerTrack - 1 : all.size();
        switch (o) {
            case Order::New:
                if (all.size() >= coop_track::Library::kMost) return house.answer("Six tracks at most. Delete one first", true);
                run_.stop();
                made_ = {};
                recording_ = true;
                return house.answer("Drive the way. P2 marks the gates");
            case Order::Save: return save(house);
            case Order::Discard:
                recording_ = false;
                return house.answer("The new track is gone");
            case Order::Stop:
                run_.stop();
                return house.answer("The race is off");
            case Order::Race:
                if (number >= all.size()) return;
                recording_ = false;
                run_.choose(all[number]);
                number_ = number;
                before_ = all[number].best;
                return house.answer(waits_ ? "Y starts the countdown" : "Go to the start of the track");
            case Order::Delete:
                if (number >= all.size()) return;
                if (run_.state != coop_track::Run::State::Off) run_.stop();
                all.erase(all.begin() + static_cast<std::ptrdiff_t>(number));
                house.changed();
                return house.answer("The track is deleted");
            default: (void)f;
        }
    }
    void record(const Frame& f, House& house) {
        if (f.mark) {
            if (made_.add(f.at[1].x, f.at[1].y, f.at[1].z)) house.answer("Gate " + std::to_string(made_.gates.size()));
            else house.answer(made_.gates.size() >= coop_track::Track::kMost ? "Ten gates is the most. Save it" : "Too close to the last gate", true);
        }
        if (f.save) save(house);
    }
    void save(House& house) {
        if (!recording_) return;
        if (made_.gates.size() < coop_track::Track::kLeast) return house.answer("A track needs three gates or more", true);
        recording_ = false;
        auto& all = house.book.tracks.tracks;
        all.push_back(made_);
        house.changed();
        run_.choose(made_);
        number_ = all.size() - 1;
        before_ = {};
        char line[120];
        std::snprintf(line, sizeof(line), "story_probe: a new track: %s", coop_track::describe(made_, number_).c_str());
        shvi::api()->log(line);
        house.answer("Saved as track " + std::to_string(all.size()) + ". Go to the start to race it");
    }
    void race(const std::array<coop_track::Gate, 2>& at, std::uint64_t now, House& house, coop_track::Library& library) {
        const auto news = run_.update(at, now);
        for (std::size_t i = 0; i < 2; ++i)
            if (news.there[i]) {
                const std::string who = i ? "P2" : "P1";
                if (!news.over) house.answer(who + " is there in " + coop_track::clock(run_.took[i]));
            }
        if (!news.over) return;
        if (number_ < library.tracks.size()) library.tracks[number_].best = run_.track.best;
        house.changed();
        std::string words;
        if (news.winner >= 0) {
            const auto w = static_cast<std::size_t>(news.winner);
            ++library.wins[w];
            words = std::string(w ? "P2" : "P1") + " wins in " + coop_track::clock(run_.took[w]);
            if (run_.took[1 - w]) {
                char ahead[32];
                std::snprintf(ahead, sizeof(ahead), ", %.1f s ahead", static_cast<double>(run_.took[1 - w] - run_.took[w]) / 1000.0);
                words += ahead;
            }
        } else if (run_.took[0] || run_.took[1]) {
            words = coop_track::clock(std::max(run_.took[0], run_.took[1]));
        } else {
            words = "Nobody got there";
        }
        for (std::size_t i = 0; i < 2; ++i)
            if (news.best[i] && before_[i]) words += i ? ". P2's best!" : ". P1's best!";
        house.answer(words);
        char line[180];
        std::snprintf(line, sizeof(line), "story_probe: race over: %s (P1 %d ms, P2 %d ms)", words.c_str(), run_.took[0], run_.took[1]);
        shvi::api()->log(line);
        const auto done = run_.track;
        run_.choose(done); // Straight back for another one.
        before_ = done.best;
    }

    coop_track::Run run_;
    coop_track::Track made_;
    PlaceBlip blip_{{"blip_style_objective", "blip_style_companion"}};
    std::array<int, 2> before_{};
    std::size_t order_ = 0, number_ = 0;
    bool on_ = false, recording_ = false, waits_ = false;
    std::uint64_t now_ = 0;
};

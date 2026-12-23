// The camera behind P2's vehicle, and people whose pose stands still. Included by coop_regression.cpp.
void test_ride() {
    using namespace coop_ride;
    // Frames of two lengths taking turns, as the two players' are. The car moves after the script, by the frame's own length.
    const auto drive = [](bool after) {
        Steps steps;
        float x = 0.0f, last = 0.030f;
        for (int i = 0; i < 400; ++i) {
            const float dt = i & 1 ? 0.040f : 0.028f;
            x += 25.0f * (after ? last : dt);
            steps.sample({x, 0, 0}, {25.0f, 0, 0}, dt, i > 0);
            last = dt;
        }
        return steps;
    };
    expect(drive(true).ahead() == 1.0f && drive(true).before() < 0.01f && drive(true).within() > 0.2f, "A car that moves after the scripts is met one step ahead.");
    expect(drive(false).ahead() == 0.0f, "One that has moved already is met where it is.");
    expect(Steps{}.ahead() == 1.0f, "Without a measurement it goes on as before.");
    // The camera stands still against the car although the frames are not equally long.
    {
        coop_split::FollowCamera camera;
        camera.start(0.0f);
        camera.speed = 25.0f;
        Seat seat;
        float y = 0.0f, least = 1e9f, most = -1e9f, lag = 0.030f;
        for (int i = 0; i < 400; ++i) {
            const float dt = i & 1 ? 0.040f : 0.028f;
            y += 25.0f * lag;
            const auto at = seat.update({-0.4f, y + 0.2f - (i & 1 ? 0.08f : 0.0f), 0.6f}, {0, y, 0}, dt, i > 0); // He is dragged along behind it a little.
            const auto view = camera.place({at.x, at.y, at.z}, true, false, dt, 1.0f, 1.7778f, [&](coop_split::Point3, coop_split::Point3) { return i % 23 == 0 ? 0.4f : 1.0f; }); // Posts.
            const float off = view.position.y + 25.0f * dt - (y + 25.0f * dt);
            if (i > 200) least = std::min(least, off), most = std::max(most, off);
            lag = dt;
        }
        expect(most - least < 0.03f, "Posts, uneven frames and a bouncing driver do not move the camera against the car.");
        expect(camera.room.times() > 10 && camera.room.held() == 0, "The posts were there and did not count.");
    }
    {
        Room room;
        float at = 7.0f, worst = 0.0f;
        for (int i = 0; i < 40; ++i) {
            const float was = at;
            at = room.update(7.0f, 0.4f, true, 0.033f);
            worst = std::max(worst, was - at);
        }
        expect(at < 3.0f && worst < 1.7f, "A wall that stays brings it closer, without a jump.");
        expect(room.update(7.0f, 0.2f, false, 0.033f) < 1.3f, "On foot a wall counts at once.");
    }
}

void test_strides() {
    using coop_strides::Watch;
    const auto walk = [](Watch& watch, int frames, bool helped, float faster = 1.0f) {
        static float phase = 0.0f;
        for (int i = 0; i < frames; ++i) {
            const int whose = i & 1;
            if (whose || helped) phase += 0.25f * faster * (helped ? 1.0f : 2.0f); // Only P2's frames move him.
            watch.sample(0.3f * std::sin(phase), 0, -0.9f, 1.5f, whose, helped, 0.033f);
        }
    };
    Watch watch;
    walk(watch, 200, false);
    expect(watch.stands(0) && !watch.stands(1), "Out of P1's sight he stands still in P1's frames.");
    watch.helping(true);
    walk(watch, 300, true);
    expect(watch.stands(0) && !watch.too_fast(), "Helped along he walks as fast as before, and it is not forgotten why.");
    Watch fast;
    walk(fast, 300, false);
    fast.helping(true);
    walk(fast, 300, true, 2.0f);
    expect(fast.too_fast(), "Twice as fast is noticed.");
    Watch idle;
    for (int i = 0; i < 100; ++i) idle.sample(0, 0, -0.9f, 0.0f, i & 1, false, 0.033f);
    expect(!idle.stands(0) && idle.frames == 0, "Somebody who stands around is no proof.");
}

void test_sway() {
    using namespace coop_sway;
    Learner learner;
    for (int i = 0; i < 600; ++i) {
        const float t = static_cast<float>(i) * 0.033f;
        learner.sample(Gait::Run, {1.5f + 0.03f * std::sin(t * 15.0f), 0.5f, 170.0f + t, -5.0f + 0.2f * std::sin(t * 15.0f), 0.0f}, true, 0.033f);
    }
    const auto run = learner.measured(Gait::Run);
    expect(std::fabs(run.up - 0.03f) < 0.007f && std::fabs(run.pitch - 0.2f) < 0.05f && run.side < 0.001f && run.yaw < 0.5f, "How far P1's camera goes up and down with his steps is measured.");
    expect(learner.count(Gait::Walk) == 0 && learner.of(Gait::Walk).up == kUsual[1].up && learner.of(Gait::Run).up > 0.022f, "What he has not shown yet comes from the clip.");
    Walker walker;
    float most = 0.0f, last = 0.0f, jump = 0.0f, riding = 0.0f;
    for (int i = 0; i < 600; ++i) {
        coop_feel::Extra extra;
        walker.add(extra, learner.of(Gait::Run), 4.0f, false, 0.016f);
        if (i > 200) most = std::max(most, std::fabs(extra.up)), jump = std::max(jump, std::fabs(extra.up - last));
        last = extra.up;
    }
    expect(most > 0.018f && most < 0.04f && jump < 0.012f, "P2's camera moves as far, and without jumps.");
    for (int i = 0; i < 200; ++i) {
        coop_feel::Extra extra;
        walker.add(extra, learner.of(Gait::Run), 30.0f, true, 0.016f);
        riding = extra.up;
    }
    expect(std::fabs(riding) < 0.0005f, "In a car it is not his feet that move him.");
}

void test_focus() {
    using namespace coop_focus;
    const std::vector<Seen> street{{1, 0.30f, 4.0f}, {2, 0.05f, 6.0f}, {3, -0.40f, 3.5f}, {4, 0.0f, 13.0f}, {5, 0.85f, 5.0f, true}};
    expect(pick(street) == 2, "Whoever is closest to the middle is picked out, and nobody across the street.");
    expect(beside(street, 2, true) == 1 && beside(street, 2, false) == 3 && beside(street, 1, true) == 5, "A flick takes the next one to that side.");
    expect(!beside(street, 3, false) && !pick({{1, 1.3f, 5.0f}}), "Nobody there is nobody.");
    expect(pick({{1, 0.02f, 5.0f}, {2, 0.4f, 3.0f, true}}) == 2, "Somebody who comes for him goes first.");
    Flick flick;
    int slow = 0, quick = 0;
    for (int i = 0; i < 60; ++i) slow += flick.update(8.0f, 0.016f);
    for (int i = 0; i < 6; ++i) quick += flick.update(45.0f, 0.016f);
    expect(slow == 0 && quick == 1, "Only a quick pull counts, and once.");
    Steer steer;
    steer.start();
    float yaw = 3.0f, pitch = 0.0f, most = 0.0f, first = 0.0f;
    for (int i = 0; i < 90; ++i) {
        const float was = yaw;
        steer.update(yaw, pitch, -3.0f, -0.1f, false, 0.016f);
        const float step = std::fabs(wrap(yaw - was));
        if (!i) first = step;
        most = std::max(most, step);
    }
    expect(std::fabs(wrap(yaw + 3.0f)) < 0.01f && first < most && most < 0.03f, "The view comes round the short way, and starts softly.");
    Mood timid(10), usual(50), hot(90);
    expect(usual.hear(Word::Greet, 1000) == Act::Nods && usual.hear(Word::Insult, 2000) == Act::Curses && !usual.angry(), "One insult gets one back.");
    expect(usual.hear(Word::Insult, 3000) == Act::Curses && usual.angry(), "The second makes him angry.");
    expect(usual.hear(Word::Calm, 4000) == Act::Settles && !usual.angry(), "He can be calmed down.");
    expect(hot.hear(Word::Insult, 1000) == Act::Curses && hot.angry() && hot.hear(Word::Provoke, 2000) == Act::Fights, "A hothead needs less, and hits.");
    expect(hot.hear(Word::Calm, 3000) == Act::Curses, "And takes longer to calm down.");
    expect(timid.hear(Word::Insult, 1000) == Act::Leaves && timid.hear(Word::Insult, 2000) == Act::Runs, "Some just want to get away.");
    for (std::uint64_t t = 4000; t < 90000; t += 100) hot.update(t);
    expect(!hot.angry(), "After a while it is forgotten.");
}

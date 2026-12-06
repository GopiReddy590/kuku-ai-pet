// Run on a computer: clang++ -std=c++17 -Wall -Wextra gestures_test.cc -o gestures_test && ./gestures_test
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <utility>

#include "../gestures.h"

using kuku::Acceleration;
using kuku::Motion;
using kuku::MotionTracker;
using kuku::Touch;
using kuku::TouchTracker;

namespace {
// Holds the finger from `from` to `to` ms, sliding `slide` pixels, then lifts. Returns every gesture seen.
struct Seen {
    int tap = 0, stroke = 0, poke = 0;
};
Seen Press(int64_t duration, int slide) {
    TouchTracker tracker;
    Seen seen;
    auto note = [&](Touch t) {
        seen.tap += t == Touch::kTap;
        seen.stroke += t == Touch::kStroke;
        seen.poke += t == Touch::kPoke;
    };
    for (int64_t t = 0; t < duration; t += 20) note(tracker.Update(true, 100 + static_cast<int>(slide * t / duration), 120, t));
    note(tracker.Update(false, 0, 0, duration));
    note(tracker.Update(false, 0, 0, duration + 20));
    return seen;
}

const kuku::MotionAxes axes{2, 1, 0, 1, 1, 1};

// Feeds a constant reading for a while and returns the last non-empty event.
Motion Hold(MotionTracker& tracker, int64_t& now, Acceleration a, int64_t duration, int* count = nullptr) {
    Motion last = Motion::kNone;
    for (int64_t end = now + duration; now < end; now += 20) {
        const Motion m = tracker.Update(a, now);
        if (m != Motion::kNone) {
            last = m;
            if (count) ++*count;
        }
    }
    return last;
}
// One stretch of sound: what the detector says, how loud it is, and for how long.
struct Sound {
    bool detected;
    float db;
    int ms;
};
constexpr Sound Voice(int ms) { return {true, -20, ms}; }
constexpr Sound Quiet(int ms) { return {false, -60, ms}; }
// A fan or a distant television: the detector calls it speech, but it is much quieter.
constexpr Sound Noise(int ms) { return {true, -45, ms}; }

// Returns when the pattern asked to send, or -1.
int64_t SendsAt(std::initializer_list<Sound> pattern, int* sends = nullptr) {
    kuku::SpeechEnd end;
    int64_t now = 0, first = -1;
    for (const Sound& sound : pattern) {
        for (const int64_t stop = now + sound.ms; now < stop; now += 20) {
            if (end.Update(true, sound.detected, sound.db, now)) {
                if (first < 0) first = now;
                if (sends) ++*sends;
            }
        }
    }
    return first;
}

void CheckSpeechEnd() {
    // Quiet, two seconds of talking, then quiet: sends 1.5 s after the talking stops.
    const int64_t at = SendsAt({Quiet(1000), Voice(2000), Quiet(4000)});
    assert(at >= 4480 && at <= 4540);
    int sends = 0;
    SendsAt({Quiet(600), Voice(1000), Quiet(9000)}, &sends);
    assert(sends == 1);
    // Silence alone, a short knock, or speech that never stops: nothing is sent.
    assert(SendsAt({Quiet(20000)}) < 0);
    assert(SendsAt({Quiet(1000), Voice(200), Quiet(5000)}) < 0);
    assert(SendsAt({Quiet(600), Voice(20000)}) < 0);
    // A pause shorter than 1.5 s does not cut the sentence.
    assert(SendsAt({Quiet(600), Voice(1000), Quiet(1200), Voice(1000), Quiet(1000)}) < 0);
    assert(SendsAt({Quiet(600), Voice(1000), Quiet(1200), Voice(1000), Quiet(2000)}) > 4800);
    // Sound during the first half second (the beep) is ignored.
    assert(SendsAt({Voice(480), Quiet(5000)}) < 0);
    // Words spoken in two short bursts add up.
    assert(SendsAt({Quiet(600), Voice(240), Quiet(300), Voice(240), Quiet(3000)}) > 0);

    // Noise the detector calls speech, after the talker stops, still lets the turn end.
    const int64_t noisy = SendsAt({Noise(1000), Voice(2000), Noise(10000)});
    assert(noisy >= 4480 && noisy <= 4700);
    // So do clicks and other brief loud sounds during the pause.
    const int64_t clicks = SendsAt({Quiet(600), Voice(2000), Quiet(500), Voice(60), Quiet(500), Voice(100), Quiet(2000)});
    assert(clicks >= 4080 && clicks <= 4200);
    // A softer end of a sentence is still speech.
    assert(SendsAt({Quiet(600), Voice(1500), {true, -30, 3000}, Quiet(1000)}) < 0);
    // Choppy speech, with short gaps between syllables, is not cut off in the middle.
    kuku::SpeechEnd choppy;
    int64_t t = 0;
    for (; t < 600; t += 20) assert(!choppy.Update(true, false, -60, t));
    for (; t < 8600; t += 20) assert(!choppy.Update(true, (t - 600) % 200 < 140, (t - 600) % 200 < 140 ? -20 : -60, t));
    bool sent = false;
    for (const int64_t stop = t + 1800; t < stop; t += 20) sent = choppy.Update(true, false, -60, t) || sent;
    assert(sent);
    // Leaving and re-entering listening starts afresh.
    kuku::SpeechEnd end;
    int64_t now = 0;
    for (; now < 2000; now += 20) assert(!end.Update(true, now > 600, -20, now));
    assert(!end.Update(false, false, -60, now));
    for (const int64_t stop = now + 5000; now < stop; now += 20) assert(!end.Update(true, false, -60, now));
}

}  // namespace

int main() {
    CheckSpeechEnd();
    Seen s = Press(120, 0);
    assert(s.tap == 1 && !s.stroke && !s.poke);
    s = Press(300, 12);  // a finger that wobbles still taps
    assert(s.tap == 1 && !s.stroke && !s.poke);
    s = Press(300, 120);
    assert(!s.tap && s.stroke == 1 && !s.poke);
    s = Press(1500, 150);  // a long stroke is one stroke, never also a poke
    assert(!s.tap && s.stroke == 1 && !s.poke);
    s = Press(1200, 0);
    assert(!s.tap && !s.stroke && s.poke == 1);
    s = Press(600, 0);  // too long for a tap, too short for a poke
    assert(!s.tap && !s.stroke && !s.poke);

    const Acceleration upright{0, -1000, 100};
    {  // resting: nothing happens, eyes centred
        MotionTracker m(axes);
        int64_t now = 0;
        int events = 0;
        Hold(m, now, upright, 20000, &events);
        int x, y;
        m.Look(x, y);
        assert(events == 0 && x == 0 && y == 0);
    }
    {  // shaking is reported once, then rests
        MotionTracker m(axes);
        int64_t now = 0;
        Hold(m, now, upright, 1000);
        int shakes = 0;
        for (int i = 0; i < 100; ++i, now += 20) {
            const Acceleration a{(i / 3) % 2 ? 900 : -900, -1000, 100};
            shakes += m.Update(a, now) == Motion::kShake;
        }
        assert(shakes == 1);
    }
    {  // a single knock is not a shake
        MotionTracker m(axes);
        int64_t now = 0;
        Hold(m, now, upright, 1000);
        assert(m.Update({1500, -1000, 100}, now) == Motion::kNone);
        now += 20;
        assert(Hold(m, now, upright, 2000) == Motion::kNone);
    }
    {  // picked up after resting, not during constant handling
        MotionTracker m(axes);
        int64_t now = 0;
        Hold(m, now, upright, 12000);
        assert(m.Update({250, -950, 150}, now) == Motion::kPickUp);
        now += 20;
        assert(m.Update(upright, now) == Motion::kNone);
    }
    {  // tilting moves the eyes, which then drift back to centre
        MotionTracker m(axes);
        int64_t now = 0;
        Hold(m, now, upright, 1000);
        Hold(m, now, {350, -930, 100}, 400);
        int x, y;
        m.Look(x, y);
        assert(x > 40);
        Hold(m, now, {350, -930, 100}, 60000);
        m.Look(x, y);
        assert(x > -10 && x < 10);
    }
    {  // face down and back
        MotionTracker m(axes);
        int64_t now = 0;
        Hold(m, now, upright, 1000);
        assert(Hold(m, now, {0, 0, -1000}, 800) == Motion::kNone);
        assert(Hold(m, now, {0, 0, -1000}, 2000) == Motion::kFaceDown && m.face_down());
        assert(Hold(m, now, upright, 2000) == Motion::kFaceUp && !m.face_down());
    }
    {  // positions measured on the device, with the axes in config.h
        const kuku::MotionAxes measured{2, -1, 1, 1, 2, 1};
        const Acceleration standing{-950, 30, -200}, screen_up{55, 60, -1004}, screen_down{-9, 43, 1044};
        MotionTracker m(measured);
        int64_t now = 0;
        int events = 0;
        Hold(m, now, standing, 3000, &events);
        Hold(m, now, screen_up, 3000);
        assert(events == 0 && !m.face_down());
        assert(Hold(m, now, screen_down, 3000) == Motion::kFaceDown);
        assert(Hold(m, now, standing, 3000) == Motion::kFaceUp);
        // Tipping back looks up; the right edge going down looks right.
        MotionTracker look(measured);
        now = 0;
        Hold(look, now, standing, 3000);
        Hold(look, now, {-780, 30, -560}, 400);
        int x, y;
        look.Look(x, y);
        assert(y < -30 && x == 0);
        MotionTracker side(measured);
        now = 0;
        Hold(side, now, standing, 3000);
        Hold(side, now, {-880, 430, -200}, 400);
        side.Look(x, y);
        assert(x > 30 && y == 0);
    }
    std::puts("gesture checks passed");
    return 0;
}

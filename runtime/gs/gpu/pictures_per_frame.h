// The frame rate target as the processor allows (gs/gpu/in_between_frames.h): how many in-between pictures a frame gets, and
// whether each of a frame's other pictures can still be ready at its time.
//
// A frame's first in-between picture is drawn as the frame comes; its others (90 and 120 a second) are drawn one after another on
// the same thread after it, and the next frame's first picture waits behind them. An other picture that would be ready after its
// time is left out with the rest of the frame's, so the next frame's first one stays on time. Before 2026-12-05 they were drawn late
// anyway, the next frame's first picture came late, and the in-between pictures went off for about a second at a time (the user's
// fights at 120: 20 to 50 such stops a minute).
// When frames leave pictures out often (3 of the last 16), one picture fewer is drawn per frame (120 -> 90 -> 60); after 10 seconds
// (300 frames) without one left out another is tried again; a try that fails within its first 75 frames doubles the wait (up to 80
// seconds). A target chosen again is tried in full at once.
// The thread's, but for perFrame (read by the game's thread as a frame begins).
#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>

class PicturesPerFrame {
public:
    // The pictures a frame gets now, for the target `target` (1 to 3 in-between pictures).
    unsigned perFrame(unsigned target) const {return std::min(std::clamp(target,1u,3u),allowed_.load());}
    // Whether the other picture `index` (1 or 2) of `count` can be ready at its time: shown `spacing` seconds after the one before,
    // the first that long after the frame's own picture; `since_start` seconds have passed since then. Expects it to take as long as
    // the ones before (a running mean); when it would not fit, the mean is lowered so a slow stretch is not held against later ones.
    bool fits(unsigned index,double spacing,double since_start) {
        if(cost_<=spacing*double(index+1)-since_start)return true;
        cost_*=0.8;
        return false;
    }
    void took(double seconds,double spacing) {cost_+=(std::min(seconds,2*spacing)-cost_)*0.25;}
    // After a frame drawn with `count` pictures, `skipped` when some were left out. Returns whether the pictures per frame were lowered.
    bool frameDone(unsigned target,unsigned count,bool skipped) {
        target=std::clamp(target,1u,3u);
        if(target!=target_) {target_=target;allowed_=3;recent_=0;quiet_=0;retry_=300;trying_=false;return false;}
        recent_=(recent_<<1)|(skipped?1u:0u);
        if(skipped) {
            quiet_=0;
            if(std::popcount(recent_&0xFFFFu)>=3 && count>1) {
                allowed_=count-1;recent_=0;
                if(trying_)retry_=std::min(retry_*2,2400u); // The try failed: wait longer before the next.
                trying_=false;
                return true;
            }
            return false;
        }
        if(++quiet_>=75 && trying_) {trying_=false;retry_=300;} // The try held.
        if(allowed_.load()>=target)return false;
        if(quiet_>=retry_) {allowed_=allowed_.load()+1;quiet_=0;recent_=0;trying_=true;}
        return false;
    }
    unsigned retryFrames() const {return retry_;}
private:
    std::atomic<unsigned> allowed_{3};
    double cost_=0.008;
    std::uint32_t recent_=0;
    unsigned quiet_=0,retry_=300,target_=0;
    bool trying_=false;
};

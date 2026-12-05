#include "gs/gpu/pictures_per_frame.h"
#include <cstdlib>
#include <iostream>

// The frame rate target as the processor allows (gs/gpu/pictures_per_frame.h).
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Pictures per frame check failed: "<<what<<'\n';std::exit(1);}}
}

int main() {
    constexpr double spacing=2.0*1001.0/60000.0/4.0; // 120 a second: about 8.3 ms between pictures.
    {
        // An other picture fits when the mean time it takes ends before its time; a slow one teaches the mean, within reason.
        PicturesPerFrame pace;
        check(pace.fits(1,spacing,0.001),"the second picture fits early in the frame");
        check(!pace.fits(2,spacing,0.020),"the third picture does not fit 20 ms in");
        for(int n=0;n<20;++n)pace.took(0.5,spacing); // A stall: counted as two spacings at most.
        check(!pace.fits(1,spacing,0.002),"after slow pictures the second one no longer fits");
        for(int n=0;n<20;++n)pace.fits(1,spacing,0.0); // Each refusal lowers the expectation.
        check(pace.fits(1,spacing,0.0),"a slow stretch is not held against later frames");
    }
    {
        // 120 (3 pictures) that leaves pictures out 3 times in 16 frames goes to 90, then 60; quiet frames bring them back.
        PicturesPerFrame pace;
        pace.frameDone(3,3,false); // The target is taken.
        check(pace.perFrame(3)==3,"the full target at first");
        pace.frameDone(3,3,true);pace.frameDone(3,3,false);pace.frameDone(3,3,true);
        check(pace.perFrame(3)==3,"two frames with pictures left out change nothing");
        check(pace.frameDone(3,3,true),"the third one lowers the pictures per frame");
        check(pace.perFrame(3)==2,"90 a second");
        for(int n=0;n<3;++n)pace.frameDone(3,2,true);
        check(pace.perFrame(3)==1,"60 a second");
        for(int n=0;n<5;++n)pace.frameDone(3,1,true);
        check(pace.perFrame(3)==1,"never fewer than one");
        for(int n=0;n<299;++n)pace.frameDone(3,1,false);
        check(pace.perFrame(3)==1,"not tried again before 300 quiet frames");
        pace.frameDone(3,1,false);
        check(pace.perFrame(3)==2,"one more picture tried after 300 quiet frames");
        for(int n=0;n<3;++n)pace.frameDone(3,2,true);
        check(pace.perFrame(3)==1 && pace.retryFrames()==600,"a try that fails at once waits twice as long");
        for(int n=0;n<600;++n)pace.frameDone(3,1,false);
        check(pace.perFrame(3)==2,"tried again after 600 quiet frames");
        for(int n=0;n<75;++n)pace.frameDone(3,2,false);
        check(pace.retryFrames()==300,"a try that holds brings the wait back");
        check(pace.perFrame(1)==1 && pace.perFrame(2)==2,"never more than the target");
    }
    {
        // A target chosen again is tried in full at once.
        PicturesPerFrame pace;
        pace.frameDone(3,3,false);
        for(int n=0;n<6;++n)pace.frameDone(3,3,true);
        check(pace.perFrame(3)<3,"lowered");
        pace.frameDone(2,2,false);pace.frameDone(3,2,false);
        check(pace.perFrame(3)==3,"the target chosen again: in full");
    }
    std::cout<<"Pictures per frame checks passed\n";
    return 0;
}

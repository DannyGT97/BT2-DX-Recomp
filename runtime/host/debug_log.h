// The debug log (the setting "Debug log" in Tech, BT2_DEBUG_LOG=<folder>): where a run's time goes, written as files a person can
// open, for finding what makes a game slow or stutter. Everything is written to the folder:
//   system.txt   the computer (Windows, processor, memory, display, graphics card), the settings and the BT2_ variables of the run
//   events.log   what happened and when: settings changed, the menu opened and closed, the scanout size, long pauses, the end
//   summary.csv  one row per second: pictures per second, the slowest and the 99th percentile picture, how many took longer than
//                1.25 fields (20.9 ms), 2 fields (33 ms), 3 fields (50 ms); the process's processor use, memory; the graphics
//                card's use, memory, clock, temperature, power (from nvidia-smi, when there is one); audio underruns
//   frames.csv   one row per picture: its time and where it went (scanout, showing, waiting for the GS threads, their work,
//                VIF1, VU1, GPU flush), the picture's size
//   input.csv    once a second, how often each face button went down: as the controller reports between fields, at the field start, and as
//                the game was given it (a gap between them means presses were lost on the way)
//   stutters.log each picture much slower than the usual one (the median of the last second, and over 25 ms) with its row and the events just before
//   hotspots.log where the game's own code spent its time in slow seconds (and every tenth second): the guest program counter sampled
//                every millisecond, the busiest 64-byte places with their share. Match the addresses to the function map (work/bt2-generation/candidates.csv)
// A picture here is one flip of the game's display. Thread-safe; written without waiting for the disk (flushed each second).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "host/video_memory.h"
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdlib.h>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string_view>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace debug_log {
struct Flip {
    unsigned flip=0,width=0,height=0;
    double picture_ms=0,scanout_ms=0,show_ms=0,gs_wait_ms=0,renderer_ms=0,vif1_ms=0,vu1_ms=0,flush_ms=0;
    unsigned fields=0,in_between_shown=0,in_between_late=0,audio_underruns=0;
    unsigned long long presented=0; // Pictures sent to the display so far (the window presenter's count).
    double pacer_wait_s=0;
};

class Log {
public:
    bool on() const {return on_;}
    std::string folder() const {return folder_.string();}

    void start(const std::filesystem::path& folder) {
        std::lock_guard guard(lock_);
        if(on_)return;
        folder_=folder;std::error_code error;std::filesystem::create_directories(folder_,error);
        events_.open(folder_/"events.log");frames_.open(folder_/"frames.csv");summary_.open(folder_/"summary.csv");stutters_.open(folder_/"stutters.log");
        frames_<<"flip,picture_ms,scanout_ms,show_ms,gs_wait_ms,renderer_ms,vif1_ms,vu1_ms,flush_ms,width,height,fields,in_between_shown,in_between_late,audio_underruns\n";
        summary_<<"seconds,pictures,fps,avg_ms,median_ms,p99_ms,max_ms,fields_per_s,over_20_9ms,over_33ms,over_50ms,cpu_percent,working_set_mb,private_mb,threads,gpu_util_percent,gpu_mem_used_mb,gpu_sm_mhz,gpu_temp_c,gpu_power_w,audio_underruns,pacer_wait_s,process_vram_mb,vram_budget_mb,presented_per_s\n";
        start_=std::chrono::steady_clock::now();window_=start_;on_=true;
        last_cpu_=cpuSeconds();last_wall_=0;
        eventLocked("Debug log started");
        gpu_thread_=std::thread([this]{gpuMonitor();});
    }
    ~Log() {
        if(!on_)return;
        {std::lock_guard guard(lock_);stop_=true;}
        {std::lock_guard guard(pc_lock_);pc_stop_=true;}
        if(pc_thread_.joinable())pc_thread_.join();
        if(gpu_thread_.joinable())gpu_thread_.join();
        std::lock_guard guard(lock_);
        flushWindow(true);
        eventLocked("Debug log ended: "+std::to_string(total_pictures_)+" pictures, slowest "+std::to_string(total_max_ms_)+" ms, "+std::to_string(total_slow_)+" over 33 ms");
        events_.flush();frames_.flush();summary_.flush();stutters_.flush();
    }

    // One row of input.csv (see above); the header is written with the first.
    void input(const std::string& row) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        if(!input_.is_open()) {
            input_.open(folder_/"input.csv");
            input_<<"unix_s,cross_between,square_between,cross_field,square_field,cross_given,square_given,circle_between,triangle_between,circle_given,triangle_given,pad_connected,struggle_buttons_setting\n";
        }
        input_<<row<<'\n';
    }
    // Samples the game's program counter every millisecond from a thread of its own (hotspots.log): where the game's code spends its time.
    void watchPc(const volatile std::uint32_t* pc) {
        if(!on_ || pc_thread_.joinable())return;
        pc_=pc;
        pc_thread_=std::thread([this]{
            while(true) {
                Sleep(1);
                {std::lock_guard guard(pc_lock_);if(pc_stop_)return;const std::uint32_t at=*pc_;++hot_[at>>6];++hot_total_;}
            }
        });
    }
    void flush() {if(!on_)return;std::lock_guard guard(lock_);events_.flush();frames_.flush();summary_.flush();stutters_.flush();}
    // Something happened (settings changed, the menu opened, ...): a line in events.log, with the time.
    void event(const std::string& text) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        eventLocked(text);
    }
    // The computer and the run, once at the start (system.txt).
    void system(const std::string& settings_text) {
        if(!on_)return;
        std::ofstream out(folder_/"system.txt");
        SYSTEM_INFO info{};GetNativeSystemInfo(&info);
        MEMORYSTATUSEX memory{sizeof memory};GlobalMemoryStatusEx(&memory);
        OSVERSIONINFOW version{sizeof version};
        out<<"Processors (logical): "<<info.dwNumberOfProcessors<<"\nProcessor: "<<registryText(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"ProcessorNameString")
           <<"\nMemory: "<<memory.ullTotalPhys/(1024*1024)<<" MB, "<<memory.ullAvailPhys/(1024*1024)<<" MB free, "<<memory.ullTotalPageFile/(1024*1024)<<" MB page file\n";
        out<<"Windows: "<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"ProductName")<<' '<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"DisplayVersion")
           <<" build "<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"CurrentBuildNumber")<<"\n";
        DEVMODEA mode{};mode.dmSize=sizeof mode;
        if(EnumDisplaySettingsA(nullptr,ENUM_CURRENT_SETTINGS,&mode))out<<"Display: "<<mode.dmPelsWidth<<" x "<<mode.dmPelsHeight<<" at "<<mode.dmDisplayFrequency<<" Hz, "<<mode.dmBitsPerPel<<" bits\n";
        out<<"Power plan / game mode are not read here.\n\nGraphics cards (nvidia-smi):\n"<<command("nvidia-smi --query-gpu=name,driver_version,memory.total,pcie.link.gen.current,pcie.link.width.current,clocks.max.sm,power.limit --format=csv")
           <<"\nSettings:\n"<<settings_text<<"\nEnvironment (BT2_*):\n";
        for(char** e=_environ;e && *e;++e)if(std::string_view(*e).starts_with("BT2_"))out<<"  "<<*e<<"\n";
    }
    // One picture (a flip): its row in frames.csv, the second's figures, and a note in stutters.log when it was slow.
    void flip(const Flip& f) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        char row[320];
        std::snprintf(row,sizeof row,"%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%u,%u,%u",f.flip,f.picture_ms,f.scanout_ms,f.show_ms,f.gs_wait_ms,f.renderer_ms,f.vif1_ms,f.vu1_ms,f.flush_ms,f.width,f.height,f.fields,f.in_between_shown,f.in_between_late,f.audio_underruns);
        frames_<<row<<'\n';
        times_.push_back(f.picture_ms);underruns_=f.audio_underruns;pacer_wait_=f.pacer_wait_s;presented_=f.presented;
        ++total_pictures_;total_max_ms_=std::max(total_max_ms_,f.picture_ms);if(f.picture_ms>33)++total_slow_;
        if(f.width!=last_width_ || f.height!=last_height_) {
            eventLocked("The picture's size is "+std::to_string(f.width)+" x "+std::to_string(f.height)+" (flip "+std::to_string(f.flip)+")");
            last_width_=f.width;last_height_=f.height;
        }
        usual_.push_back(f.picture_ms);if(usual_.size()>60)usual_.pop_front();
        double median_now=16.7;
        {std::vector<double> sorted(usual_.begin(),usual_.end());std::sort(sorted.begin(),sorted.end());median_now=sorted[sorted.size()/2];}
        fields_now_=f.fields;
        if(f.picture_ms>25 && f.picture_ms>1.6*median_now+3) {
            stutters_<<std::fixed<<seconds()<<" s  flip "<<f.flip<<": "<<f.picture_ms<<" ms (usual "<<median_now<<"; scanout "<<f.scanout_ms<<", show "<<f.show_ms<<", waited for GS "<<f.gs_wait_ms<<", GS work "<<f.renderer_ms
                     <<", VIF1 "<<f.vif1_ms<<", VU1 "<<f.vu1_ms<<", flush "<<f.flush_ms<<"); size "<<f.width<<" x "<<f.height<<"\n";
            for(const auto& line:recent_)stutters_<<"      before: "<<line<<"\n";
        }
        if(seconds()-window_s_>=1.0)flushWindow(false);
    }

private:
    bool on_=false;std::filesystem::path folder_;std::mutex lock_;std::ofstream events_,frames_,summary_,stutters_,input_,hotspots_;
    std::chrono::steady_clock::time_point start_,window_;double window_s_=0,last_cpu_=0,last_wall_=0;
    std::vector<double> times_;unsigned long long presented_=0,last_presented_=0;unsigned underruns_=0,last_width_=0,last_height_=0;double pacer_wait_=0;
    std::deque<double> usual_;unsigned long last_fields_=0,fields_now_=0;double last_fields_s_=0;
    std::mutex pc_lock_;std::unordered_map<std::uint32_t,unsigned> hot_;unsigned hot_total_=0;const volatile std::uint32_t* pc_=nullptr;std::thread pc_thread_;bool pc_stop_=false;
    std::deque<std::string> recent_;unsigned long total_pictures_=0,total_slow_=0;double total_max_ms_=0;
    std::thread gpu_thread_;bool stop_=false;
    std::string gpu_="";std::mutex gpu_lock_; // The latest nvidia-smi line.

    double seconds() const {return std::chrono::duration<double>(std::chrono::steady_clock::now()-start_).count();}
    void eventLocked(const std::string& text) {
        char stamp[32];std::snprintf(stamp,sizeof stamp,"%9.3f s  ",seconds());
        const std::string line=std::string(stamp)+text;
        events_<<line<<'\n';recent_.push_back(line);if(recent_.size()>8)recent_.pop_front();
    }
    static double cpuSeconds() {
        FILETIME created,exited,kernel,user;
        if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return 0;
        const auto value=[](const FILETIME& t){return double((std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime)/1e7;};
        return value(kernel)+value(user);
    }
    void flushWindow(bool final) {
        const double now=seconds(),wall=now-window_s_;
        if(times_.empty() || wall<=0) {window_s_=now;return;}
        std::vector<double> sorted=times_;std::sort(sorted.begin(),sorted.end());
        double sum=0;unsigned over209=0,over33=0,over50=0;
        for(const double t:times_) {sum+=t;if(t>20.9)++over209;if(t>33)++over33;if(t>50)++over50;}
        const double p99=sorted[std::min(sorted.size()-1,std::size_t(double(sorted.size())*0.99))],median=sorted[sorted.size()/2];
        const double fields_per_s=wall>0?double(fields_now_-last_fields_)/wall:0;last_fields_=fields_now_;
        const bool slow=double(times_.size())/wall<0.85*(1000.0/std::max(median,1.0)) || p99>2.2*median+5 || fields_per_s<50;
        const double cpu=cpuSeconds();const double cpu_percent=wall>0?(cpu-last_cpu_)/wall*100.0:0;last_cpu_=cpu;
        PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof memory;GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof memory);
        DWORD threads=0;
        if(HANDLE snapshot=CreateToolhelp32SnapshotCompat()) {threads=countThreads(snapshot);CloseHandle(snapshot);}
        std::string gpu;{std::lock_guard guard(gpu_lock_);gpu=gpu_;}
        if(gpu.empty())gpu=",,,,";
        char row[400];
        std::snprintf(row,sizeof row,"%.1f,%zu,%.1f,%.2f,%.2f,%.2f,%.2f,%.1f,%u,%u,%u,%.0f,%zu,%zu,%lu,",now,times_.size(),double(times_.size())/wall,sum/double(times_.size()),median,p99,sorted.back(),fields_per_s,over209,over33,over50,cpu_percent,
                      size_t(memory.WorkingSetSize/(1024*1024)),size_t(memory.PrivateUsage/(1024*1024)),threads);
        const auto vram=video_memory::query();
        const double presented_rate=wall>0 && presented_>=last_presented_?double(presented_-last_presented_)/wall:0;last_presented_=presented_;
        summary_<<row<<gpu<<','<<underruns_<<','<<pacer_wait_<<','<<(vram.known?std::to_string(vram.used>>20):std::string())<<','<<(vram.known?std::to_string(vram.budget>>20):std::string())<<','<<presented_rate<<'\n';
        if(slow && !final)
            eventLocked("A slow second: "+std::to_string(times_.size())+" pictures (usual "+std::to_string(int(median))+" ms), slowest "+std::to_string(int(sorted.back()))+" ms, the game ran "+std::to_string(int(fields_per_s))+" fields a second, process CPU "+std::to_string(int(cpu_percent))+" %, graphics card (use %, memory MB, clock MHz, C, W) "+gpu);
        if(slow || int(now)%10==0)writeHotSpots(now,slow);
        times_.clear();window_s_=now;
        events_.flush();frames_.flush();summary_.flush();stutters_.flush();input_.flush();
    }
    void writeHotSpots(double now,bool slow) {
        std::unordered_map<std::uint32_t,unsigned> spots;unsigned total=0;
        {std::lock_guard guard(pc_lock_);spots.swap(hot_);total=hot_total_;hot_total_=0;}
        if(!total)return;
        std::vector<std::pair<unsigned,std::uint32_t>> order;
        for(const auto& [place,count]:spots)order.push_back({count,place});
        std::sort(order.rbegin(),order.rend());
        if(!hotspots_.is_open())hotspots_.open(folder_/"hotspots.log");
        hotspots_<<std::fixed<<std::setprecision(1)<<now<<" s ("<<(slow?"slow":"regular")<<", "<<total<<" samples):";
        for(std::size_t n=0;n<order.size() && n<10;++n)hotspots_<<"  0x"<<std::hex<<(order[n].second<<6)<<std::dec<<" "<<100.0*order[n].first/total<<"%";
        hotspots_<<"\n";hotspots_.flush();
    }
    // Windows keeps the toolhelp snapshot in tlhelp32.h; declared here to avoid including it everywhere.
    static HANDLE CreateToolhelp32SnapshotCompat();
    static DWORD countThreads(HANDLE);
    static std::string registryText(const wchar_t* key,const wchar_t* name) {
        wchar_t buffer[256]{};DWORD size=sizeof buffer;HKEY handle;
        if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,key,0,KEY_READ|KEY_WOW64_64KEY,&handle)!=ERROR_SUCCESS)return "?";
        const bool ok=RegQueryValueExW(handle,name,nullptr,nullptr,reinterpret_cast<LPBYTE>(buffer),&size)==ERROR_SUCCESS;RegCloseKey(handle);
        if(!ok)return "?";
        char narrow[256]{};WideCharToMultiByte(CP_UTF8,0,buffer,-1,narrow,sizeof narrow,nullptr,nullptr);return narrow;
    }
    // Runs a command without a window and returns what it printed (empty when it is not there).
    static std::string command(const std::string& text) {
        SECURITY_ATTRIBUTES attributes{sizeof attributes,nullptr,TRUE};HANDLE read=nullptr,write=nullptr;
        if(!CreatePipe(&read,&write,&attributes,0))return {};
        SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
        STARTUPINFOA startup{};startup.cb=sizeof startup;startup.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;startup.hStdOutput=write;startup.hStdError=write;
        PROCESS_INFORMATION process{};std::string line=text;
        std::string out;
        if(CreateProcessA(nullptr,line.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)) {
            CloseHandle(write);write=nullptr;
            char buffer[512];DWORD got=0;
            while(ReadFile(read,buffer,sizeof buffer,&got,nullptr) && got)out.append(buffer,got);
            WaitForSingleObject(process.hProcess,2000);CloseHandle(process.hProcess);CloseHandle(process.hThread);
        }
        if(write)CloseHandle(write);
        CloseHandle(read);
        return out;
    }
    // nvidia-smi once a second (when there is an NVIDIA card): use, memory, clock, temperature, power.
    void gpuMonitor() {
        while(true) {
            {std::lock_guard guard(lock_);if(stop_)return;}
            const std::string out=command("nvidia-smi --query-gpu=utilization.gpu,memory.used,clocks.sm,temperature.gpu,power.draw --format=csv,noheader,nounits");
            if(out.empty()) {return;} // No nvidia-smi: the columns stay empty.
            std::string line=out.substr(0,out.find('\n'));
            line.erase(std::remove(line.begin(),line.end(),' '),line.end());
            line.erase(std::remove(line.begin(),line.end(),'\r'),line.end());
            {std::lock_guard guard(gpu_lock_);gpu_=line;}
            for(int n=0;n<8;++n) {Sleep(100);std::lock_guard guard(lock_);if(stop_)return;}
        }
    }
};

inline Log& instance() {static Log log;return log;}
inline bool enabled() {return instance().on();}
inline void event(const std::string& text) {instance().event(text);}
}

#include <tlhelp32.h>
inline HANDLE debug_log::Log::CreateToolhelp32SnapshotCompat() {return CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);}
inline DWORD debug_log::Log::countThreads(HANDLE snapshot) {
    THREADENTRY32 entry{sizeof entry};DWORD count=0,pid=GetCurrentProcessId();
    if(Thread32First(snapshot,&entry))do if(entry.th32OwnerProcessID==pid)++count;while(Thread32Next(snapshot,&entry));
    return count;
}
#endif

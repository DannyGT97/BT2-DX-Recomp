// The internal resolution each frame rate target settled at (probe/entry_probe.cpp, "Degrade"), kept between sessions in a small
// file (user/auto-resolution next to the settings): a fight then starts at it instead of stepping down from the chosen one, each step
// a stall (the user, 2026-12-05: "nada más entrar al escenario hay un bajón tremendo hasta que pasan unos segundos"). One line per
// chosen sample count and target: `<samples> <pictures between> <samples used>`. A missing or unreadable file is no memory.
#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace resolution_memory {

// The samples used for each target (index 1 to 3: the pictures between two of the game's), 0 where none is known, for the
// chosen sample count `samples`.
inline std::array<unsigned,4> load(const std::filesystem::path& file,unsigned samples) {
    std::array<unsigned,4> caps{};
    std::ifstream in(file);std::string line;
    while(std::getline(in,line)) {
        std::istringstream fields(line);unsigned chosen=0,target=0,used=0;
        if(fields>>chosen>>target>>used && chosen==samples && target>=1 && target<=3 && used>=1 && used<=chosen)caps[target]=used;
    }
    return caps;
}

// Writes `caps` for `samples`, keeping the lines of other sample counts.
inline void save(const std::filesystem::path& file,unsigned samples,const std::array<unsigned,4>& caps) {
    std::vector<std::string> kept;
    {
        std::ifstream in(file);std::string line;
        while(std::getline(in,line)) {
            std::istringstream fields(line);unsigned chosen=0;
            if(fields>>chosen && chosen!=samples)kept.push_back(line);
        }
    }
    std::ofstream out(file,std::ios::trunc);
    for(const auto& line:kept)out<<line<<'\n';
    for(unsigned target=1;target<=3;++target)if(caps[target])out<<samples<<' '<<target<<' '<<caps[target]<<'\n';
}

}

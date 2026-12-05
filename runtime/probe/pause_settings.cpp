#include "pause_settings.h"
#include "ee/ee_runtime.h"
#include "host/debug_log.h"
#include "host/live_flags.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {
constexpr std::uint32_t system_pointer=0x3876A0,message_table_at=0x24; // The text bank's table: the system structure's word +0x24.
// The pause menus (function 0x1061B8 returns one by the pause kind): each a menu structure {rows, row count, ... +0x18 the chosen row,
// +0x1C the window type, 4 while it is open}; a row is 0x20 bytes: ids of its text (u16 per language, the message index minus 22),
// +4 the action, +8 the submenu, +0xC its code.
constexpr std::uint32_t menus[]={0x33F920,0x33F9D8,0x33FB68,0x33FC40,0x33FD18,0x33FF80,0x33FDB0,0x33FE68,0x33FAB0};
constexpr std::uint32_t row_size=0x20,rows_at=0,count_at=4,chosen_at=0x18,type_at=0x1C,type_open=4;
constexpr std::uint32_t new_rows=0x1F00000,new_rows_step=0x140; // Free main memory (unused in every dump of a fight), at its end.
constexpr unsigned message_index=76,first_row_id_base=22;  // "Extension 8": the index of the message; a row's id is the index minus 22.
constexpr std::uint32_t no_action=0x0E;                   // The pause switch's "nothing" (probe: FUN_001066E8, case 0xE).
constexpr std::uint16_t cross=1u<<14;

EeRuntime* runtime_=nullptr;
std::function<std::uint16_t()> previous_presses;
struct Extended {std::uint32_t menu,old_count;};
std::vector<Extended> extended;
bool tried=false;unsigned fields=0;

std::uint32_t word(std::uint32_t a) {std::uint32_t v=0;a&=0x1FFFFFF;if(a+4<=runtime_->memory().size())std::memcpy(&v,runtime_->memory().data()+a,4);return v;}
std::uint16_t half(std::uint32_t a) {std::uint16_t v=0;a&=0x1FFFFFF;if(a+2<=runtime_->memory().size())std::memcpy(&v,runtime_->memory().data()+a,2);return v;}
void put(std::uint32_t a,std::uint32_t v) {a&=0x1FFFFFF;if(a+4<=runtime_->memory().size())std::memcpy(runtime_->memory().data()+a,&v,4);}

// The menu looks like a pause menu of this game: rows in the data region, the first an image row, a few rows after it.
bool plausible(std::uint32_t menu) {
    const std::uint32_t rows=word(menu+rows_at),count=word(menu+count_at);
    if(rows<0x330000 || rows>=0x340000 || count<3 || count>9)return false;
    if(half(rows)!=0xFFFF || word(rows+4)!=1)return false;
    for(std::uint32_t k=1;k<count;++k)if(half(rows+k*row_size)>200 || word(rows+k*row_size+4)>40)return false;
    return true;
}

// The message of the extra row: "Settings", written into the text bank's slot of the unused "Extension 8".
void writeText() {
    const std::uint32_t system=word(system_pointer);
    if(system<0x100000 || system>=0x2000000)return;
    const std::uint32_t table=word(system+message_table_at);
    if(table<0x100000 || table>=0x2000000)return;
    const std::uint32_t slot=table+(word(table+4*message_index)&~3u);
    if(slot<0x100000 || slot>=0x1FFFF00 || half(slot)!=0xFEFF)return; // A slot starts with the byte order mark.
    static const char16_t settings[]=u"Settings";
    if(std::memcmp(runtime_->memory().data()+((slot+2)&0x1FFFFFF),settings,sizeof settings)!=0) {
        std::memset(runtime_->memory().data()+((slot+2)&0x1FFFFFF),0,0x3C);
        std::memcpy(runtime_->memory().data()+((slot+2)&0x1FFFFFF),settings,sizeof settings);
    }
}

void extend() {
    tried=true;
    for(const std::uint32_t menu:menus)if(!plausible(menu)) {
        std::cerr<<"Pause settings: the pause menu at 0x"<<std::hex<<menu<<std::dec<<" is not as expected; the Settings line is not added"<<std::endl;
        debug_log::event("Pause settings: the pause tables are not the expected ones; no Settings line");
        return;
    }
    unsigned k=0;
    for(const std::uint32_t menu:menus) {
        const std::uint32_t rows=word(menu+rows_at),count=word(menu+count_at),place=new_rows+k++*new_rows_step;
        std::memcpy(runtime_->memory().data()+place,runtime_->memory().data()+rows,count*row_size);
        // The new row: a copy of the second row (a plain one: the first after the image row), as no submenu and no code opens.
        std::uint8_t* row=runtime_->memory().data()+place+count*row_size;
        std::memcpy(row,runtime_->memory().data()+rows+row_size,row_size);
        const std::uint16_t id=std::uint16_t(message_index-first_row_id_base);
        std::memcpy(row,&id,2);std::memcpy(row+2,&id,2);
        const std::uint32_t action=no_action,none=0;
        std::memcpy(row+4,&action,4);std::memcpy(row+8,&none,4);std::memcpy(row+0xC,&none,4);
        put(menu+rows_at,place);put(menu+count_at,count+1);
        extended.push_back({menu,count});
    }
    std::cerr<<"Pause settings: a Settings line added to "<<extended.size()<<" pause menus"<<std::endl;
    debug_log::event("Pause settings: a Settings line added to the game's pause menus");
}

std::uint16_t perField() {
    const std::uint16_t other=previous_presses?previous_presses():std::uint16_t(0);
    ++fields;
    if(!tried && fields>120)extend(); // The game is up (its data is in place).
    if(!extended.empty()) {
        writeText();
        bool selected=false;
        for(const auto& e:extended)
            if(word(e.menu+type_at)==type_open && word(e.menu+chosen_at)==e.old_count)selected=true; // The extra row is the last one.
        live_flags::settings_row_selected=selected;
    }
    return other;
}
}

namespace pause_settings {
void install(EeRuntime& runtime) {
    runtime_=&runtime;previous_presses=runtime.pad_presses;runtime.pad_presses=perField;
}
}

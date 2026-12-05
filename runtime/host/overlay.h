// The in-game menu (docs/plans/launcher/LAUNCHER_PLAN.md, Overlay): shown over the dimmed game
// picture while the game stands still. Changes take effect and are saved at once.
#pragma once
#ifdef _WIN32
#include "host/menu_host.h"

enum class OverlayResult {Resume,Title,Launcher,Quit};

// `applied` runs after every change, after the settings were saved. `close_after_ms` and `last_drawn`
// serve the pause test: the menu closes by itself and hands back the last picture it drew.
inline OverlayResult runOverlay(Settings& settings,const std::string& settings_path,ViewerWindow& window,HostInput& input,
                                const DisplayFrame& picture,const std::function<void()>& applied,unsigned close_after_ms=0,DisplayFrame* last_drawn=nullptr);

// An online battle's menu: both games stand still while it is open (`keep_alive`, run every 100 ms, keeps the session
// going and throws when it ends), and it only resumes or ends the battle; Launcher: end it (the other player is told).
inline OverlayResult runOnlineOverlay(ViewerWindow& window,HostInput& input,const DisplayFrame& picture,const std::function<void()>& keep_alive,unsigned close_after_ms=0) {
    MenuHost host(window,input);host.close_after_ms=close_after_ms; // The pause test closes it by itself.
    OverlayResult result=OverlayResult::Resume;
    MenuScreen main;main.title="Paused (online battle)";
    main.entries.push_back(menuAction("Resume",[&]{host.finished=true;},"The other player's game waits meanwhile."));
    main.entries.push_back(menuAction("End online battle",[&] {
        MenuScreen screen;screen.title="End the online battle?";
        screen.entries.push_back(menuAction("No, go back",[&host]{host.menu.close();}));
        screen.entries.push_back(menuAction("Yes",[&host,&result]{result=OverlayResult::Launcher;host.finished=true;},"The other player is told, and you return to the launcher."));
        host.menu.open(std::move(screen));
    },"Leaves the battle and returns to the launcher; the other player is told."));
    host.menu.open(std::move(main));
    host.menu.on_leave_root=[&]{host.finished=true;}; // Back resumes.
    host.every(100,keep_alive);
    if(!host.run("BT2 Recomp - paused",&picture))return OverlayResult::Launcher; // The window closed: leave the battle.
    return result;
}

// The in-game menu's first screen and what it leads to (the settings with tabs, the confirmations); `result` is set by the
// entries that end the game, and `host.finished` by the ones that close the menu.
inline void openOverlayMenu(MenuHost& host,Settings& settings,const std::function<void()>& changed,OverlayResult& result) {
    const auto confirmed=[&host,&result](const char* title,OverlayResult chosen) {
        MenuScreen screen;screen.title=title;
        screen.entries.push_back(menuAction("No, go back",[&host]{host.menu.close();}));
        screen.entries.push_back(menuAction("Yes",[&host,&result,chosen]{result=chosen;host.finished=true;},"Progress that the game has not saved is lost."));
        host.menu.open(std::move(screen));
    };
    // The menu is the settings with tabs (menu_screens::settingsTabs) from the start; the ways out of the game are its last tab,
    // "Exit" (L1 from Video reaches it). Back (Triangle, Escape) resumes the game: no "Resume" line (the user, 2026-12-05).
    std::vector<MenuEntry> exits;
    exits.push_back(menuAction("Return to the title screen",[=]{confirmed("Return to the title screen?",OverlayResult::Title);},"Starts the game again; the logos and films pass in fast forward."));
    exits.push_back(menuAction("Quit to the launcher",[=]{confirmed("Quit to the launcher?",OverlayResult::Launcher);},"Progress the game has not saved is lost."));
    exits.push_back(menuAction("Quit game",[=]{confirmed("Quit the game?",OverlayResult::Quit);},"Progress the game has not saved is lost."));
    MenuScreen main=menu_screens::settingsTabs(host,settings,changed,{},{},std::move(exits));
    host.menu.open(std::move(main));
    host.menu.on_leave_root=[&host]{host.finished=true;}; // Back resumes.
}

inline OverlayResult runOverlay(Settings& settings,const std::string& settings_path,ViewerWindow& window,HostInput& input,
                                const DisplayFrame& picture,const std::function<void()>& applied,unsigned close_after_ms,DisplayFrame* last_drawn) {
    MenuHost host(window,input);host.close_after_ms=close_after_ms;
    OverlayResult result=OverlayResult::Resume;
    const std::function<void()> changed=[&] {settings.save(settings_path);applied();};
    openOverlayMenu(host,settings,changed,result);
    const bool open=host.run("BT2 Recomp - paused",&picture);
    if(last_drawn)*last_drawn=host.last_drawn;
    if(!open)return OverlayResult::Quit;
    return result;
}

// The same menu running beside the game (the game goes on and shows around the menu's panel, so what a setting changes can
// be watched as it is changed): one `step` per field of the game; the pads are not the game's meanwhile.
class OverlayMenu {
public:
    OverlayResult result=OverlayResult::Resume;
    OverlayMenu(Settings& settings,const std::string& path,ViewerWindow& window,HostInput& input,std::function<void()> applied)
        :host_(window,input),window_(window) {
        changed_=[&settings,path,applied]{settings.save(path);applied();};
        openOverlayMenu(host_,settings,changed_,result);
        host_.beginBeside();
    }
    void close() {host_.finished=true;}
    // True while the menu is open; draws the panel (at most every few steps) and gives it to the window.
    bool step() {
        if(!host_.stepBeside()) {window_.clearPanel();return false;}
        // Drawn when a press changed something, and twice a second otherwise (the chosen line's light): drawing a panel this size takes
        // tens of milliseconds, which the game's thread would lose each time (the debug log of 2026-12-04 showed a dip every fourth field).
        const bool pressed=host_.presses()!=shown_presses_ || host_.menu.screen().highlighted!=shown_highlight_ || host_.menu.screen().tab!=shown_tab_ || host_.menu.depth()!=shown_depth_;
        if(pressed || ++since_>=30) {
            auto [width,height]=window_.clientSize();
            // The whole height at the left, about three fifths of the width; the game's picture is shown small at the right (ViewerWindow::setPreview).
            const unsigned h=std::min<unsigned>(unsigned(height),2200),w=std::min<unsigned>(unsigned(width)*62/100,unsigned(h)*11/10+300);
            if(w>100 && h>100) {window_.setPanel(host_.sidePicture(w,h));window_.setPreview(true);}
            shown_presses_=host_.presses();shown_highlight_=host_.menu.screen().highlighted;shown_tab_=host_.menu.screen().tab;shown_depth_=unsigned(host_.menu.depth());since_=0;
        }
        return true;
    }
private:
    MenuHost host_;ViewerWindow& window_;std::function<void()> changed_;
    unsigned shown_highlight_=~0u,shown_tab_=~0u,shown_depth_=0,since_=0,shown_presses_=~0u;
};
#endif

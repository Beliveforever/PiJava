#include "glass_pause.hpp"
#include "woplay_data_view.h"
static gbastation::menus::CoreCommand phone_pause_menu(){
    using namespace gbastation;
    using C=menus::CoreCommand;
    const auto jar=VMS_PLAT(g_launched_path);
    host_freeze236(true);
    host_render_lifecycle::barrier();
    std::vector<u32> pixels(1280*720);
    compose_host_surface(pixels.data(),1280,"",true,true);
    auto* rgba=reinterpret_cast<const uint8_t*>(pixels.data());
    resources::Image frame{1280,720,{rgba,rgba+pixels.size()*4}};
    close_presenter();
    auto configure=[&](menus::CoreActions& a){
        a.capacity=[](menus::SlotGroup g){return g==menus::SlotGroup::Manual?1:0;};
        a.state=[&](menus::SlotGroup,int){menus::StateSlot slot;slot.occupied=instant_state_exists(jar);return slot;};
        a.command=[&](C cmd,menus::SlotGroup,int){
            if(cmd==C::SaveState)sheet_save_instant_state(jar);
            if(cmd==C::LoadState)restore_instant_state(jar);
            if(cmd==C::DeleteState)delete_instant_state(jar);
        };
        a.editGameData=[view=PhoneDataView{}](float scale) mutable {view.draw(g_data_session,scale);};
    };
    auto result=C::Resume;
    try {result=woplay::switchGlass(frame,configure,{});}
    catch(const std::exception& e){log_line(std::string("WoPlay menu: ")+e.what());}
    if(g_data_session.busy())g_data_session.cancel();
    wo_reload_options();
    auto& settings=VMS_PLAT(g_menu_settings);
    settings.bezel=std::atoi(wo_option("bezel","7"));
    settings.filter=static_cast<display_filter::Filter>(std::atoi(wo_option("filter","0")));
    settings.rotation=std::atoi(wo_option("rotation","0"));
    settings.show_fps=std::atoi(wo_option("fps","1"))!=0;
    VMS_EXEC(g_speed_cap)=std::atoi(wo_option("speed","0"));
    g_keymap_active=host_keymap::lookup(g_keymaps,g_keymap_id);
    read_woplay_keymap();g_keymap_tracker.clear();g_keymap_blocked=~u64(0);
    g_controller_legends.invalidate();VMS_RS(g_fb_dirty)=true;
    if(result!=C::Exit)select_presenter();
    host_freeze236(false);
    return result;
}

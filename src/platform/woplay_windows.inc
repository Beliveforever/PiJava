// SDL host for a single MIDlet selected in the WoPlay library.
#include "../host_speed.h"
#include "../phone_bindings.h"
#include "windows_glass.hpp"
#include "woplay_data_view.h"
static std::string instant_state_path(const std::string&) {
    return (std::filesystem::u8path(wo_state_dir())/"instant.sav").u8string();
}
#include "../instant_state.inc"

static int phoneKey(SDL_Keycode key) {
    if(key>=SDLK_0 && key<=SDLK_9) return int(key);
    if(key>=SDLK_KP_1 && key<=SDLK_KP_9) return '1'+(key-SDLK_KP_1);
    switch(key) {
        case SDLK_UP: return -1;
        case SDLK_DOWN: return -2;
        case SDLK_LEFT: return -3;
        case SDLK_RIGHT: return -4;
        case SDLK_KP_0: return '0';
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return -5;
        case SDLK_q: return -6;
        case SDLK_e: return -7;
        case SDLK_ASTERISK: case SDLK_KP_MULTIPLY: return '*';
        case SDLK_HASH: case SDLK_h: return '#';
        default: return 0;
    }
}

int main() {
    if(!wo_open_game("pijava")) return 1;
    SDL_SetMainReady();
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER)!=0) { wo_finish(SDL_GetError());return 1; }
    const std::string jar=wo_rom();
    const auto modulePath=std::filesystem::u8path(wo_module_dir());
    log_open((std::filesystem::u8path(wo_state_dir())/"pijava.log").u8string().c_str(),true);
    VMS_PLAT(g_boot_ms)=now_ms();
    configure_runtime_diagnostics();
    std::vector<uint8_t> data;
    std::string error;
    if(!read_whole(jar,data)||!unzip(data,VMS_CL(g_jar_files),error)){wo_finish("Cannot read MIDlet JAR");SDL_Quit();return 1;}
    const auto identity=rms_jar_identity(data.data(),data.size());
    unpack_nested_jars();
    load_props();load_sidecar_jad(jar);
    auto midlet=manifest_midlet();
    if(midlet.empty()) midlet=find_midlet_class();
    if(midlet.empty()){wo_finish("Missing MIDlet entry");SDL_Quit();return 1;}
    std::replace(midlet.begin(),midlet.end(),'.','/');
    select_screen_sidecar(jar,identity);
    VMS_CL(g_classpath).push_back((modulePath/"classes").u8string());
    VMS_RS(g_fb).assign(size_t(VMS_RS(g_screen_w))*VMS_RS(g_screen_h)*3,0);
    auto* window=SDL_CreateWindow(wo_title(),SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1280,720,SDL_WINDOW_RESIZABLE);
    auto* renderer=window?SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC):nullptr;
    if(!renderer && window) renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!renderer){wo_finish(SDL_GetError());SDL_Quit();return 1;}
    SDL_AudioSpec want{};want.freq=48000;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    woAudioDevice=SDL_OpenAudioDevice(nullptr,0,&want,nullptr,0);
    if(woAudioDevice) SDL_PauseAudioDevice(woAudioDevice,0);
    _putenv_s("J2ME_RMS_DIR",wo_save_dir());
    launch_class(midlet,identity,false);wo_game_loaded();
    VMS_EXEC(g_speed_cap)=std::atoi(wo_option("speed","0"));
    SDL_Texture* texture=nullptr;int tw=0,th=0;
    SDL_GameController* pad=nullptr;std::set<int> pressed;
    host_keymap::Config phoneMap;
    const auto standard=VMS_CL(g_jar_files).count("BioMain.class") && VMS_CL(g_jar_files).count("BioCanvas.class");
    auto reloadMap=[&]{
        phoneMap={};
        const std::string mode=wo_option("phone.mode","legacy");
        if(mode=="custom"){
            phoneMap.automatic=false;
            for(int phone=0;phone<host_keymap::PhoneCount;++phone)
                for(int slot=0;slot<host_keymap::SlotCount;++slot){
                    const auto key="phone."+std::to_string(phone)+"."+std::to_string(slot);
                    phoneMap.bindings[phone][slot]=std::atoi(wo_option(key.c_str(),"-1"));
                }
        }else if(mode=="legacy"){phoneMap.automatic=false;phoneMap.bindings=host_keymap::defaults(true);}
    };
    reloadMap();
    std::set<int> keyboard;
    host_keymap::Tracker controller;
    int turns=std::atoi(wo_option("rotation","0"))%4;
    bool fps=std::atoi(wo_option("fps","1"))!=0;
    const std::string caption=std::string(wo_title())+" · F1 菜单 · F5 存档 · F8 读档";
    SDL_SetWindowTitle(window,caption.c_str());
    Uint32 noticeUntil=0;
    bool bilinear=std::atoi(wo_option("filter","0"))==1;
    auto nextTitle=SDL_GetTicks();int frames=0;
    auto paint=[&]{
        const int w=std::max(1,tw),h=std::max(1,th);
        int rw,rh;SDL_GetRendererOutputSize(renderer,&rw,&rh);
        const double scale=std::min(double(rw)/(turns%2?h:w),double(rh)/(turns%2?w:h));
        SDL_Rect dst{0,0,int(w*scale),int(h*scale)};dst.x=(rw-dst.w)/2;dst.y=(rh-dst.h)/2;
        SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);SDL_RenderCopyEx(renderer,texture,nullptr,&dst,turns*90,nullptr,SDL_FLIP_NONE);
    };
    game_data::Session dataSearch;
    bool running=true;
    while(running && VMS_EXEC(g_midlet_state)!=MidletState::Destroyed) {
        const auto start=SDL_GetTicks();
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if((e.type==SDL_KEYDOWN && woplay::pauseRequested(e)) || (e.type==SDL_CONTROLLERBUTTONDOWN && (e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSTICK || e.cbutton.button==SDL_CONTROLLER_BUTTON_GUIDE))){
                for(int held:pressed) dispatch_key(held,true);
                pressed.clear();keyboard.clear();controller.clear();
                host_freeze236(true);
                if(woAudioDevice) SDL_PauseAudioDevice(woAudioDevice,1);
                using namespace gbastation::menus;
                woplay::PauseCallbacks callbacks;
                callbacks.redraw=paint;
                callbacks.settingsChanged=[&]{
                    reloadMap();
                    turns=std::atoi(wo_option("rotation","0"))%4;
                    fps=std::atoi(wo_option("fps","1"))!=0;
                    bilinear=std::atoi(wo_option("filter","0"))==1;
                    if(texture) SDL_SetTextureScaleMode(texture,bilinear?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
                    VMS_EXEC(g_speed_cap)=std::atoi(wo_option("speed","0"));
                };
                callbacks.configure=[&](CoreActions& actions){
                    actions.editGameData=[&,view=PhoneDataView{}](float scale) mutable {view.draw(dataSearch,scale);};
                    actions.capacity=[](SlotGroup group){return group==SlotGroup::Manual?1:0;};
                    actions.state=[&](SlotGroup,int){ StateSlot slot;slot.occupied=std::filesystem::is_regular_file(std::filesystem::u8path(instant_state_path(jar)));return slot;};
                    actions.command=[&](CoreCommand command,SlotGroup,int){
                        if(command==CoreCommand::SaveState) sheet_save_instant_state(jar);
                        if(command==CoreCommand::LoadState) restore_instant_state(jar,identity);
                        if(command==CoreCommand::DeleteState) std::filesystem::remove(std::filesystem::u8path(instant_state_path(jar)));
                    };
                };
                int x,y,width,height,rw,rh;
                SDL_GetWindowPosition(window,&x,&y);SDL_GetWindowSize(window,&width,&height);
                SDL_GetRendererOutputSize(renderer,&rw,&rh);
                paint();
                gbastation::resources::Image frame{rw,rh,std::vector<uint8_t>(size_t(rw)*rh*4)};
                if(SDL_RenderReadPixels(renderer,nullptr,SDL_PIXELFORMAT_RGBA32,frame.rgba.data(),rw*4)<0)frame={};
                auto command=CoreCommand::Resume;
                try {command=woplay::windowsGlass(x,y,width,height,frame,callbacks);}
                catch(const std::exception& e){log_line(std::string("WoPlay menu: ")+e.what());}
                host_freeze236(false);
                SDL_RaiseWindow(window);
                if(command==CoreCommand::Exit) running=false;
                if(command==CoreCommand::Reset || command==CoreCommand::Restart){
                    select_screen_sidecar(jar,identity);
                    launch_class(midlet,identity,false);
                }
                if(woAudioDevice){SDL_ClearQueuedAudio(woAudioDevice);SDL_PauseAudioDevice(woAudioDevice,0);}
                continue;
            }
            int code=0;bool release=false;
            if(e.type==SDL_QUIT) running=false;
            else if(e.type==SDL_CONTROLLERDEVICEADDED && !pad) pad=SDL_GameControllerOpen(e.cdevice.which);
            else if(e.type==SDL_CONTROLLERDEVICEREMOVED && pad && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))==e.cdevice.which) {
                SDL_GameControllerClose(pad);pad=nullptr;
                for(int held:pressed) dispatch_key(held,true);
                pressed.clear();keyboard.clear();controller.clear();
            } else if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
                for(int held:pressed) dispatch_key(held,true);
                pressed.clear();keyboard.clear();controller.clear();
            } else if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP) {
                if(e.key.repeat) continue;
                if(e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_F5 || e.key.keysym.sym==SDLK_F8)) {
                    const bool saving=e.key.keysym.sym==SDLK_F5;
                    const bool ok=saving ? sheet_save_instant_state(jar) : restore_instant_state(jar,identity);
                    if(!saving && ok) { pressed.clear(); if(woAudioDevice) SDL_ClearQueuedAudio(woAudioDevice); }
                    const char* message=saving ? (ok?"存档成功":"存档失败") : (ok?"读档成功":"读档失败");
                    SDL_SetWindowTitle(window,(caption+" · "+message).c_str());
                    noticeUntil=SDL_GetTicks()+2500;
                }
                code=phoneKey(e.key.keysym.sym);release=e.type==SDL_KEYUP;
            }
            if(code){if(release)keyboard.erase(code);else keyboard.insert(code);}
        }
        std::set<int> active=keyboard;
        if(pad && (SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){
            using namespace host_keymap;
            uint32_t mask=0;
            const std::pair<Input,SDL_GameControllerButton> buttons[]={
                {A,SDL_CONTROLLER_BUTTON_A},{B,SDL_CONTROLLER_BUTTON_B},{X,SDL_CONTROLLER_BUTTON_X},
                {Y,SDL_CONTROLLER_BUTTON_Y},{L,SDL_CONTROLLER_BUTTON_LEFTSHOULDER},{R,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
                {Plus,SDL_CONTROLLER_BUTTON_START},{Minus,SDL_CONTROLLER_BUTTON_BACK},{R3,SDL_CONTROLLER_BUTTON_RIGHTSTICK},
                {DUp,SDL_CONTROLLER_BUTTON_DPAD_UP},{DDown,SDL_CONTROLLER_BUTTON_DPAD_DOWN},
                {DLeft,SDL_CONTROLLER_BUTTON_DPAD_LEFT},{DRight,SDL_CONTROLLER_BUTTON_DPAD_RIGHT}};
            for(auto [input,button]:buttons)if(SDL_GameControllerGetButton(pad,button))mask|=1u<<input;
            const auto axis=[&](SDL_GameControllerAxis id,Input negative,Input positive){
                int v=SDL_GameControllerGetAxis(pad,id);if(v < -16000)mask|=1u<<negative;if(v>16000)mask|=1u<<positive;
            };
            axis(SDL_CONTROLLER_AXIS_LEFTX,SLeft,SRight);axis(SDL_CONTROLLER_AXIS_LEFTY,SUp,SDown);
            axis(SDL_CONTROLLER_AXIS_RIGHTX,RLeft,RRight);axis(SDL_CONTROLLER_AXIS_RIGHTY,RUp,RDown);
            if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16000)mask|=1u<<ZL;
            if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16000)mask|=1u<<ZR;
            const auto mapped=codes(phoneMap,standard,mask);active.insert(mapped.begin(),mapped.end());
        }
        controller.update(active,[](int code,bool released){dispatch_key(code,released);});
        pressed=std::move(active);
        if(!running) break;
        VMS_PLAT(g_key_states)=0;
        for(int held:pressed){int action=game_key_action(held);if(action)VMS_PLAT(g_key_states)|=1<<action;}
        if(auto* key=game_canvas_state(VMS_RS(g_current),"keyHeld"))key->i=VMS_PLAT(g_key_states);
        host_lifecycle_poll242();
        sched_game_work(false,[]{},[](int64_t ms){if(ms>0) SDL_Delay(Uint32(ms));});
        const int w=VMS_RS(g_screen_w),h=VMS_RS(g_screen_h);
        if(w!=tw || h!=th) {
            SDL_DestroyTexture(texture);tw=w;th=h;
            texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB24,SDL_TEXTUREACCESS_STREAMING,w,h);
            if(!texture){error=SDL_GetError();break;}
            SDL_SetTextureScaleMode(texture,bilinear?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
        }
        SDL_UpdateTexture(texture,nullptr,VMS_RS(g_fb).data(),w*3);
        paint();SDL_RenderPresent(renderer);
        ++frames;
        if(SDL_GetTicks()-nextTitle>=1000){
            if(SDL_TICKS_PASSED(SDL_GetTicks(),noticeUntil))
                SDL_SetWindowTitle(window,(fps?caption+" · "+std::to_string(frames)+" FPS":caption).c_str());
            nextTitle=SDL_GetTicks();frames=0;
        }
        const auto duration=SDL_GetTicks()-start;if(duration<16)SDL_Delay(16-duration);
    }
    lifecycle_destroy();native_prep_runtime::shutdown();p7::pool().shutdown();
    if(pad) SDL_GameControllerClose(pad);
    if(woAudioDevice)SDL_CloseAudioDevice(woAudioDevice);
    SDL_DestroyTexture(texture);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);SDL_Quit();
    wo_finish(error.empty()?nullptr:error.c_str());return error.empty()?0:1;
}

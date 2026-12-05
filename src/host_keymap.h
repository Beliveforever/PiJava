#pragma once
// Host configuration only: never part of VM serialization or JAR identity.
#include "host_menu_settings.h"
#include "phone_bindings.h"
#include <array>
#include <map>
#include <set>
#include <sstream>

namespace host_keymap {
struct Store { Config global;std::map<std::string,Config> games; };
inline bool valid_id(const std::string& id) {
    if(id.size()!=64)return false;
    return id.find_first_not_of("0123456789abcdef")==std::string::npos;
}
inline Config lookup(const Store& s,const std::string& id) {
    auto it=s.games.find(id);return it==s.games.end()?s.global:it->second;
}
// A compact host file is read once, not one file per JAR or per button press.
inline bool parse(const std::string& record,Store& out) {
    if(record.size()>4*1024*1024)return false;
    std::istringstream stream(record);std::string line;
    if(!std::getline(stream,line))return false;
    const int stored_slots=line=="J2ME_KEYMAP 1"?2:line=="J2ME_KEYMAP 2"?SlotCount:0;
    if(!stored_slots)return false;
    Store loaded;bool saw_global=false;
    while(std::getline(stream,line)) {
        std::istringstream row(line);std::string id,mode,token;Config c;
        if(!(row>>id>>mode) || (id!="global"&&!valid_id(id)))return false;
        if(mode=="custom") {
            c.automatic=false;
            for(auto& slots:c.bindings)for(int slot=0;slot<stored_slots;++slot) {
                auto& value=slots[slot];
                if(!(row>>token))return false;
                if(token=="-1")value=none;
                else {
                    if(token.empty() || token.size()>2 || token.find_first_not_of("0123456789")!=std::string::npos)return false;
                    value=0;for(char digit:token)value=value*10+digit-'0';
                }
            }
        } else if(mode!="auto")return false;
        if(row>>token || !valid(c))return false;
        if(id=="global") {if(saw_global)return false;saw_global=true;loaded.global=c;}
        else if(!loaded.games.emplace(id,c).second || loaded.games.size()>8192)return false;
    }
    if(!saw_global)return false;
    out=std::move(loaded);return true;
}
inline std::string serialize(const Store& s) {
    std::ostringstream out;out<<"J2ME_KEYMAP 2\n";
    const auto row=[&](const std::string& id,const Config& c) {
        out<<id<<(c.automatic?" auto":" custom");
        if(!c.automatic)for(auto slots:c.bindings)for(int i:slots)out<<' '<<i;
        out<<'\n';
    };
    row("global",s.global);for(const auto& entry:s.games)row(entry.first,entry.second);return out.str();
}
inline bool load(const std::string& path,Store& out) {
    using namespace host_menu::settings_detail;
    const auto status=file_status(path);
    const std::string source=status==FileStatus::missing?path+".previous":path;
    if(status==FileStatus::error)return false;
    std::ifstream file(source,std::ios::binary);if(!file)return false;
    std::string record;char buffer[4096];
    while(file) {file.read(buffer,sizeof buffer);record.append(buffer,size_t(file.gcount()));if(record.size()>4*1024*1024)return false;}
    return !file.bad() && parse(record,out);
}
inline bool save(const std::string& path,const Store& s) {
    if(s.games.size()>8192 || !valid(s.global))return false;
    for(const auto& e:s.games)if(!valid_id(e.first)||!valid(e.second))return false;
    return host_menu::save_record(path,serialize(s));
}
inline bool commit(const std::string& path,Store& s,const std::string& id,const Config& c,bool global) {
    if(!valid_id(id)||!valid(c))return false;
    Store next=s;
    if(global) {next.global=c;next.games.erase(id);}else next.games[id]=c;
    if(!save(path,next))return false;
    s=std::move(next);return true;
}
enum class Phase { Phone, Slot, Choice };
enum class Page { SaveExit, Keymap, Data };
enum class Pending { None, Delete, Exit };
struct ChoiceRepeat {
    int direction=0;int64_t next=0;
    void reset(){*this=ChoiceRepeat{};}
    int update(bool eligible,int held,bool pressed,int64_t now,bool suppress=false){
        if(!eligible||!held||suppress){reset();return 0;}
        if(pressed||held!=direction){direction=held;next=now+320;return held;}
        if(now<next)return 0;
        next=now+80;return held;
    }
};
struct Editor {
    bool open=false,global=false,standard=false,was_paused=false,note_error=false;
    int phone=N5,slot=0,choice=0;
    Phase phase=Phase::Phone;
    Page page=Page::SaveExit;
    Pending pending=Pending::None;
    int save_selection=0;
    bool save_note_error=false,save_note_neutral=false;
    std::string save_note;
    Config draft;
    ChoiceRepeat choice_repeat;
    std::string name,id,note;
    void begin(const Store& s,const std::string& game_id,const std::string& game_name,bool stdkeys,bool paused) {
        const Page reopen_page=id==game_id?page:Page::SaveExit;
        *this=Editor{};page=reopen_page;open=true;id=game_id;name=game_name;standard=stdkeys;was_paused=paused;draft=lookup(s,id);
    }
};
inline std::pair<int,int> position(int p) {
    if(p<6)return {p%3,p/3};
    if(p==Down)return {1,2};
    return {(p-N1)%3,3+(p-N1)/3};
}
inline void move_phone(Editor& e,int dx,int dy) {
    const auto pos=position(e.phone);
    for(int step=1;step<7;++step) {
        int x=pos.first+dx*step,y=pos.second+dy*step;
        if(x<0||x>2||y<0||y>6)return;
        for(int p=0;p<PhoneCount;++p)if(position(p)==std::make_pair(x,y)){e.phone=p;return;}
    }
}
enum class Action { Up, Down, Left, Right, Confirm, Back, Reset, Global, Save, Close, PreviousPage, NextPage, Clear };
enum class Result { None, Close, Save, SaveInstant, LoadInstant, DeleteInstant, ExitGame };
inline Result act(Editor& e,Action a) {
    if(a!=Action::Up&&a!=Action::Down&&a!=Action::Left&&a!=Action::Right)e.choice_repeat.reset();
    if(a==Action::Close)return Result::Close;
    if(a==Action::PreviousPage || a==Action::NextPage) {
        if(e.pending==Pending::None)e.page=static_cast<Page>((int(e.page)+(a==Action::NextPage?1:2))%3);
        return Result::None;
    }
    if(e.page==Page::Data)return a==Action::Back?Result::Close:Result::None;
    if(e.page==Page::SaveExit) {
        if(e.pending!=Pending::None) {
            if(a==Action::Back)e.pending=Pending::None;
            else if(a==Action::Confirm){const auto result=e.pending==Pending::Delete?Result::DeleteInstant:Result::ExitGame;e.pending=Pending::None;return result;}
        } else if(a==Action::Back)return Result::Close;
        else if(a==Action::Up || a==Action::Left)e.save_selection=std::max(0,e.save_selection-1);
        else if(a==Action::Down || a==Action::Right)e.save_selection=std::min(4,e.save_selection+1);
        else if(a==Action::Confirm) {
            if(e.save_selection==0)return Result::Close;
            if(e.save_selection==1)return Result::SaveInstant;
            if(e.save_selection==2)return Result::LoadInstant;
            e.pending=e.save_selection==3?Pending::Delete:Pending::Exit;
        }
        return Result::None;
    }
    if(a==Action::Save)return Result::Save;
    if(a==Action::Clear){e.draft.automatic=false;e.draft.bindings=empty_bindings();e.phase=Phase::Phone;e.note="已清除全部映射，请按 + 保存";e.note_error=false;return Result::None;}
    if(a==Action::Reset){e.draft=Config{};e.phase=Phase::Phone;e.note="已恢复默认，请按 + 保存";e.note_error=false;return Result::None;}
    if(a==Action::Global){e.global=!e.global;e.note=e.global?"已切换为全局映射，请按 + 保存":"已切换为当前游戏映射，请按 + 保存";e.note_error=false;return Result::None;}
    if(a==Action::Back) {
        if(e.phase==Phase::Choice)e.phase=Phase::Slot;
        else if(e.phase==Phase::Slot)e.phase=Phase::Phone;
        else return Result::Close;
    } else if(a==Action::Confirm) {
        if(e.phase==Phase::Phone){e.phase=Phase::Slot;e.slot=0;}
        else if(e.phase==Phase::Slot){e.phase=Phase::Choice;e.choice=choice_for_input(effective(e.draft,e.standard)[e.phone][e.slot]);}
        else {assign(e.draft,e.standard,e.phone,e.slot,choice_inputs[e.choice]);e.phase=Phase::Slot;e.note="已修改，按 + 保存";e.note_error=false;}
    } else {
        int delta=a==Action::Down||a==Action::Right?1:-1;
        if(e.phase==Phase::Phone)move_phone(e,a==Action::Left?-1:a==Action::Right?1:0,a==Action::Up?-1:a==Action::Down?1:0);
        else if(e.phase==Phase::Slot)e.slot=(e.slot+delta+SlotCount)%SlotCount;
        else e.choice=(e.choice+delta+InputCount+1)%(InputCount+1);
    }
    return Result::None;
}
} // namespace host_keymap

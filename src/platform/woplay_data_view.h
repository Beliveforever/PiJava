#pragma once
#include <charconv>
#include "woplay/ui_components/components.hpp"

// Operates on VM fields and array elements. Indices belong to the paused
// session that produced the search results.
class PhoneDataView {
    int64_t value_=0;
    int editing_=-2; // -2 closed, -1 search value, otherwise a result index
    char digits_[24]{};
    std::string prompt_,error_;

    void edit(int index,int64_t value,std::string prompt){
        editing_=index;prompt_=std::move(prompt);error_.clear();
        std::snprintf(digits_,sizeof(digits_),"%lld",static_cast<long long>(value));
    }
    static bool button(const char* id,const std::string& label,float x,float y,float w,float h,float scale){
        using namespace gbastation;
        return ui::capsule(id,{{x,y},{x+w,y+h}},resources::Fonts{ImGui::GetFont()},
                           label.c_str(),nullptr,nullptr,false,scale).activated;
    }
    static void advance(ImVec2 origin,float height){
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy({1,height});
    }
    void numberPad(game_data::Session& session,float scale){
        ImGui::TextUnformatted(prompt_.c_str());
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,12*scale);
        ImGui::InputText("##integer",digits_,sizeof(digits_),ImGuiInputTextFlags_CharsDecimal);
        ImGui::PopStyleVar();
        auto origin=ImGui::GetCursorScreenPos();
        const float gap=6*scale,h=37*scale,w=(ImGui::GetContentRegionAvail().x-3*gap)/4;
        const char* keys[]={"1","2","3","删除","4","5","6","清空","7","8","9","变号","取消","0","00","确认"};
        for(int i=0;i<16;++i){
            if(!button(keys[i],keys[i],origin.x+(i%4)*(w+gap),origin.y+(i/4)*(h+gap),w,h,scale))continue;
            std::string next=digits_;
            if(i==12){editing_=-2;break;}
            if(i==15){
                int64_t parsed=0;
                auto result=std::from_chars(next.data(),next.data()+next.size(),parsed);
                if(result.ec!=std::errc{} || result.ptr!=next.data()+next.size()){
                    error_="请输入有效的 64 位整数";
                }else{
                    if(editing_<0)value_=parsed;
                    else session.write(editing_,parsed);
                    editing_=-2;
                }
                break;
            }
            if(i==3){if(!next.empty())next.pop_back();}
            else if(i==7)next.clear();
            else if(i==11){if(!next.empty()&&next.front()=='-')next.erase(0,1);else next.insert(0,"-");}
            else{if(next=="0")next.clear();next+=keys[i];}
            if(next.size()<sizeof(digits_))std::snprintf(digits_,sizeof(digits_),"%s",next.c_str());
            error_.clear();
        }
        advance(origin,4*(h+gap));
        ImGui::TextUnformatted(error_.c_str());
    }
public:
    void draw(game_data::Session& session,float scale){
        session.valid();
        if(session.busy())session.step(16384);
        if(editing_!=-2){numberPad(session,scale);return;}
        ImGui::TextUnformatted("游戏数据");
        const float width=ImGui::GetContentRegionAvail().x,gap=8*scale,h=44*scale;
        auto origin=ImGui::GetCursorScreenPos();
        const float half=(width-gap)/2;
        const char types[]={'I','S','B','J','C','*'};
        const char* names[]={"32 位整数","16 位整数","8 位整数","64 位整数","字符","全部整数"};
        int type=0;while(type<5 && types[type]!=session.type())++type;
        ImGui::BeginDisabled(session.busy());
        if(button("value","数值    "+std::to_string(value_),origin.x,origin.y,half,h,scale))edit(-1,value_,"搜索数值");
        if(button("type",names[type],origin.x+half+gap,origin.y,half,h,scale))session.set_type(types[(type+1)%6]);
        advance(origin,h+gap);
        origin=ImGui::GetCursorScreenPos();
        const float third=(width-2*gap)/3;
        if(button("search","首次搜索",origin.x,origin.y,third,h,scale))session.begin(value_,false);
        ImGui::BeginDisabled(!session.ready());
        if(button("filter","继续筛选",origin.x+third+gap,origin.y,third,h,scale))session.begin(value_,true);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        if(button("clear",session.busy()?"取消搜索":"清除结果",origin.x+2*(third+gap),origin.y,third,h,scale))session.reset();
        advance(origin,h+gap);
        if(!session.note.empty())ImGui::TextWrapped("%s",session.note.c_str());
        if(!session.ready())return;
        ImGui::Text("搜索结果  %zu",session.count());
        ImGuiListClipper rows;
        const float pitch=h+ImGui::GetStyle().ItemSpacing.y;
        rows.Begin(static_cast<int>(session.count()),pitch);
        while(rows.Step())for(int i=rows.DisplayStart;i<rows.DisplayEnd;++i){
            int64_t value=0;
            origin=ImGui::GetCursorScreenPos();
            if(session.read(i,value)){
                ImGui::PushID(i);
                auto label=session.label(i);
                if(button("edit",label+"    "+std::to_string(value),origin.x,origin.y,width,h,scale))edit(i,value,label);
                ImGui::PopID();
            }
            advance(origin,h);
        }
    }
};

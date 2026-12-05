#pragma once
#include <array>
#include <set>
#include <cstdint>

namespace host_keymap {
enum Phone { SoftL, Up, SoftR, Left, Fire, Right, Down, N1, N2, N3, N4, N5, N6, N7, N8, N9, Star, N0, Hash, PhoneCount };
// L3 is the only reserved application input. IDs are append-only for config compatibility.
enum Input { A, B, X, L, R, ZL, ZR, Plus, Minus, R3, DUp, DDown, DLeft, DRight, SUp, SDown, SLeft, SRight, Y, RUp, RDown, RLeft, RRight, InputCount };
constexpr int none = -1;
inline bool is_direction(int i){return (i>=DUp&&i<=SRight)||(i>=RUp&&i<=RRight);}
constexpr int phone_codes[] = {-6,-1,-7,-3,-5,-4,-2,49,50,51,52,53,54,55,56,57,42,48,35};
constexpr const char* phone_names[] = {"左软键","↑","右软键","←","确认","→","↓","1","2","3","4","5","6","7","8","9","*","0","#"};
constexpr const char* input_names[] = {"A","B","X","L","R","ZL","ZR","+","−","R3","十字↑","十字↓","十字←","十字→","左摇↑","左摇↓","左摇←","左摇→","Y","右摇↑","右摇↓","右摇←","右摇→"};
// Display order is independent of the stable IDs stored in keymap.cfg.
constexpr std::array<int,InputCount+1> choice_inputs = {{none,A,B,X,Y,L,R,ZL,ZR,Plus,Minus,
    DUp,DDown,DLeft,DRight,SUp,SDown,SLeft,SRight,RUp,RDown,RLeft,RRight,R3}};
inline int choice_for_input(int input) {
    for(int choice=0;choice<=InputCount;++choice)if(choice_inputs[choice]==input)return choice;
    return 0;
}
constexpr int SlotCount=3;
using Bindings = std::array<std::array<int,SlotCount>, PhoneCount>;
inline Bindings empty_bindings() { Bindings b{}; for(auto& slots:b)slots.fill(none);return b; }
inline Bindings defaults(bool standard) {
    Bindings b=empty_bindings();
    b[SoftL][0]=X;b[SoftR][0]=B;b[standard?Fire:N5][0]=A;
    b[Fire][standard?1:0]=Y;
    b[N1][0]=L;b[N3][0]=R;b[N7][0]=ZL;b[N9][0]=ZR;
    b[Star][0]=Minus;b[Hash][0]=Plus;b[N0][0]=R3;
    b[standard?Up:N2][0]=DUp;b[standard?Down:N8][0]=DDown;
    b[standard?Left:N4][0]=DLeft;b[standard?Right:N6][0]=DRight;
    b[Up][standard?1:0]=SUp;b[Down][standard?1:0]=SDown;
    b[Left][standard?1:0]=SLeft;b[Right][standard?1:0]=SRight;
    b[N2][2]=RUp;b[N8][2]=RDown;b[N4][2]=RLeft;b[N6][2]=RRight;
    return b;
}
struct Config { bool automatic=true; Bindings bindings=empty_bindings(); };
inline Bindings effective(const Config& c,bool standard) { return c.automatic?defaults(standard):c.bindings; }
inline bool valid(const Config& c) {
    for(const auto& slots:c.bindings) {
        for(int i:slots)if(i<none || i>=InputCount)return false;
        for(int a=0;a<SlotCount;++a)for(int b=a+1;b<SlotCount;++b)
            if(slots[a]!=none && slots[a]==slots[b])return false;
    }
    return true;
}
inline bool assign(Config& c,bool standard,int phone,int slot,int input) {
    if(phone<0 || phone>=PhoneCount || slot<0 || slot>=SlotCount || input<none || input>=InputCount)return false;
    c.bindings=effective(c,standard);c.automatic=false;
    // Other phone keys may intentionally share this physical input.
    if(input!=none)for(int other=0;other<SlotCount;++other)if(other!=slot && c.bindings[phone][other]==input)c.bindings[phone][other]=none;
    c.bindings[phone][slot]=input;return true;
}
inline std::set<int> codes(const Config& c,bool standard,uint32_t held) {
    std::set<int> out;const auto b=effective(c,standard);
    for(int p=0;p<PhoneCount;++p)for(int i:b[p])if(i>=0 && i<InputCount && (held&(1u<<i)))out.insert(phone_codes[p]);
    return out;
}
struct Tracker {
    std::set<int> pressed;
    template<class Emit> void update(const std::set<int>& next,Emit emit) {
        for(int key:pressed)if(!next.count(key))emit(key,true);
        for(int key:next)if(!pressed.count(key))emit(key,false);
        pressed=next;
    }
    void clear(){pressed.clear();}
};
}

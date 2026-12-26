#pragma once
// Who changed the first instructions of a game function the settings page needs: for radio.log, and to know the one
// change the radio can work on top of. Reads code, never runs or changes it.
#include "menu_vise_route.hpp"
#include <cstdio>
#include <string>

namespace fm::pause_row {
// Where a jump at `at` goes: the shapes hook libraries write. 0: not one of them.
inline uintptr_t jump_target(const unsigned char* at) noexcept {
    if(!vise_route::code_page(at,14))return 0;
    if(at[0]==0xe9){
        int32_t to=0;std::memcpy(&to,at+1,sizeof to);
        return reinterpret_cast<uintptr_t>(at)+5+static_cast<intptr_t>(to);
    }
    uintptr_t to=0;
    if(at[0]==0xff && at[1]==0x25){   // jmp [rip+x]: the address may be next to it or elsewhere
        int32_t off=0;std::memcpy(&off,at+2,sizeof off);
        const auto cell=at+6+static_cast<intptr_t>(off);
        MEMORY_BASIC_INFORMATION m{};
        if(!VirtualQuery(cell,&m,sizeof m) || m.State!=MEM_COMMIT || (m.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
           reinterpret_cast<uintptr_t>(cell)+sizeof to>reinterpret_cast<uintptr_t>(m.BaseAddress)+m.RegionSize)return 0;
        std::memcpy(&to,cell,sizeof to);
        return to;
    }
    if(at[0]==0x48 && at[1]==0xb8 && at[10]==0xff && at[11]==0xe0)std::memcpy(&to,at+2,sizeof to);   // mov rax / jmp rax
    return to;
}

// Where the jump at a function's entry ends (0: no jump there). A near jump usually lands on a small stub that jumps on.
inline uintptr_t jump_end(const unsigned char* entry) noexcept {
    auto to=jump_target(entry);
    for(int hop=0;to && hop<4;++hop){
        const auto next=jump_target(reinterpret_cast<const unsigned char*>(to));
        if(!next)break;
        to=next;
    }
    return to;
}
// The module `at` is in, without its folder. Empty: none.
inline std::wstring module_at(uintptr_t at,HMODULE& module){
    wchar_t path[1024]{};
    module=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<const wchar_t*>(at),&module) ||
       !GetModuleFileNameW(module,path,DWORD(std::size(path)-1)))return {};
    const std::wstring full=path;
    return full.substr(full.find_last_of(L"\\/")+1);   // (npos+1: the whole of it)
}

// LarpMoreBetter hooks the Settings rows itself (larp_hal.dll), with a five byte jump. The radio's hook can go in front:
// it passes every page that isn't its own on. Only that module, only that shape, and only over the game's own code.
inline bool runner_hook(const unsigned char* entry,const unsigned char* expected,size_t len,
                        const wchar_t* runner=L"larp_hal.dll"){
    if(!entry || len<=5 || entry[0]!=0xe9 || std::memcmp(entry+5,expected+5,len-5)!=0)return false;
    const auto to=jump_end(entry);
    HMODULE module=nullptr;
    return to && _wcsicmp(module_at(to,module).c_str(),runner)==0 && vise_route::image_region(module,to,1)==PAGE_EXECUTE_READ;
}

inline std::string entry_owner(const unsigned char* entry,const unsigned char* expected,size_t len){
    std::string out="now";
    for(size_t i=0;i<len;++i){char b[4];std::snprintf(b,sizeof b," %02X",entry[i]);out+=b;}
    const auto to=jump_end(entry);
    if(!to)return out+": changed, not a jump to another module";
    HMODULE module=nullptr;
    if(const auto name=module_at(to,module);!name.empty()){
        char text[260]{},off[32];
        WideCharToMultiByte(CP_UTF8,0,name.c_str(),-1,text,int(sizeof text)-1,nullptr,nullptr);
        std::snprintf(off,sizeof off,"+%llX",static_cast<unsigned long long>(to-reinterpret_cast<uintptr_t>(module)));
        out+=": a jump to "+std::string(text)+off;
    }else out+=": a jump to code outside any module";
    // The game's own code behind the jump says it is the same function, only hooked. (An instruction the jump cut in
    // two may be padded: up to 3 bytes.)
    const size_t rest=3+(entry[0]==0xe9?5:entry[0]==0xff?(entry[2]|entry[3]|entry[4]|entry[5]?6:14):12);
    if(rest>=len)return out;
    return out+(std::memcmp(entry+rest,expected+rest,len-rest)==0?"; the rest is the game's own":"; the rest differs too");
}
} // namespace fm::pause_row

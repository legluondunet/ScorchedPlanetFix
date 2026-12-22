/* SPDX-License-Identifier: GPL-3.0-or-later
 * Scorched Planet PE32 WinMM binding, for the verified game executable only.
 * Never modifies an on-disk executable, system DLL or unrelated module.
 * Included by the shared session implementation. */
#ifndef SCORCHED_WINMM_BINDING_H
#define SCORCHED_WINMM_BINDING_H
_Static_assert(sizeof(void*)==4,"Scorched game binding is x86 only");

typedef struct {
    DWORD *slot[3];
    DWORD original[3],replacement[3];
} ScWinmmBinding;

static void *sc_game_range(unsigned char *base,DWORD size,DWORD rva,SIZE_T length){
    if(rva>size||length>size-rva||!length)return NULL;
    MEMORY_BASIC_INFORMATION m;
    unsigned char *p=base+rva;
    if(VirtualQuery(p,&m,sizeof(m))!=sizeof(m)||m.AllocationBase!=base||
       m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))||
       (m.Protect&0xffu)==PAGE_EXECUTE)return NULL;
    uintptr_t offset=(uintptr_t)p-(uintptr_t)m.BaseAddress;
    if(offset>m.RegionSize||length>m.RegionSize-offset)return NULL;
    return p;
}
static int sc_game_name(unsigned char *base,DWORD size,DWORD rva,const char *name,int fold){
    for(DWORD i=0;i<64;i++){
        if(rva>size||i>=size-rva)return 0;
        const unsigned char *p=sc_game_range(base,size,rva+i,1);
        if(!p)return 0;
        unsigned char c=*p,w=(unsigned char)name[i];
        if(fold&&c>='A'&&c<='Z')c+=32;
        if(c!=w)return 0;
        if(!w)return 1;
    }
    return 0;
}
static int sc_find_game_imports(unsigned char *base,const char *dll,
                                const char *const *names,unsigned count,DWORD **slots){
    if(!base||!dll||!names||!slots||!count||count>3u)return 0;
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return 0;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32)||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_IMPORT)return 0;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    if(size<4096||size>32u*1024u*1024u)return 0;
    IMAGE_DATA_DIRECTORY dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if(!dir.VirtualAddress||dir.VirtualAddress>size||dir.Size>size-dir.VirtualAddress)return 0;
    DWORD *found[3]={NULL,NULL,NULL};
    unsigned dlls=0,ended=0;
    for(DWORD i=0;i<dir.Size/sizeof(IMAGE_IMPORT_DESCRIPTOR)&&i<128u;i++){
        IMAGE_IMPORT_DESCRIPTOR *d=sc_game_range(base,size,dir.VirtualAddress+i*sizeof(*d),sizeof(*d));
        if(!d)return 0;
        if(!d->Name&&!d->FirstThunk&&!d->OriginalFirstThunk){ended=1;break;}
        if(!sc_game_name(base,size,d->Name,dll,1))continue;
        if(++dlls!=1||!d->OriginalFirstThunk||!d->FirstThunk||
           (d->OriginalFirstThunk&3u)||(d->FirstThunk&3u))return 0;
        unsigned thunk_end=0;
        for(DWORD j=0;j<256u;j++){
            DWORD delta=j*sizeof(DWORD);
            if(d->OriginalFirstThunk>size||d->FirstThunk>size||
               delta>size-d->OriginalFirstThunk||delta>size-d->FirstThunk)return 0;
            DWORD *name=sc_game_range(base,size,d->OriginalFirstThunk+delta,sizeof(DWORD));
            DWORD *slot=sc_game_range(base,size,d->FirstThunk+delta,sizeof(DWORD));
            if(!name||!slot)return 0;
            if(!*name){thunk_end=1;break;}
            if(*name&IMAGE_ORDINAL_FLAG32)continue;
            if(*name>size||size-*name<3u)return 0;
            for(unsigned k=0;k<count;k++)if(sc_game_name(base,size,*name+2,names[k],0)){
                if(found[k])return 0;
                found[k]=slot;
            }
        }
        if(!thunk_end)return 0;
    }
    if(!ended||dlls!=1)return 0;
    for(unsigned k=0;k<count;k++)if(!found[k])return 0;
    for(unsigned k=0;k<count;k++)slots[k]=found[k];
    return 1;
}
static int sc_find_game_winmm(unsigned char *base,ScWinmmBinding *b){
    static const char *const names[3]={"joyGetNumDevs","joyGetDevCapsA","joyGetPosEx"};
    return b&&sc_find_game_imports(base,"winmm.dll",names,3,b->slot);
}
/* Both game executables dispatch input through three five-way switches
 * sharing the same engine state (0 menu, 1 briefing, 2 mission,
 * 3 results, 4 movie). Match the switch shape AND its jump table rather
 * than assuming a data RVA for every language/renderer. Read only. */
static DWORD sc_game_u32(const unsigned char *p){
    return (DWORD)p[0]|((DWORD)p[1]<<8)|((DWORD)p[2]<<16)|((DWORD)p[3]<<24);
}
static const volatile DWORD *sc_find_game_phase(unsigned char *base){
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return NULL;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32))return NULL;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    DWORD sections=(DWORD)dos->e_lfanew+4u+sizeof(IMAGE_FILE_HEADER)+nt->FileHeader.SizeOfOptionalHeader;
    IMAGE_SECTION_HEADER *first=sc_game_range(base,4096,sections,sizeof(*first));
    if(!first||!(first->Characteristics&IMAGE_SCN_CNT_CODE)||
       !(first->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
       first->VirtualAddress!=nt->OptionalHeader.BaseOfCode)return NULL;
    DWORD lo=first->VirtualAddress,length=first->Misc.VirtualSize;
    if(size<4096||size>32u*1024u*1024u||length<24u||length>0x200000u)return NULL;
    const unsigned char *code=sc_game_range(base,size,lo,length);
    if(!code)return NULL;
    DWORD image=(DWORD)(uintptr_t)base,found=0;
    unsigned matches=0;
    for(DWORD i=0;i<=length-24u;i++){
        const unsigned char *p=code+i;
        if(p[0]!=0x53||p[1]!=0xa1||p[6]!=0x56||p[7]!=0x83||
           p[8]!=0xf8||p[9]!=4||p[10]!=0x57||p[11]!=0x0f||p[12]!=0x87||
           p[17]!=0xff||p[18]!=0x24||p[19]!=0x85)continue;
        DWORD state=sc_game_u32(p+2),table=sc_game_u32(p+20);
        DWORD at=image+lo+i;
        if(table<at+24u||table-at>0x300u||table<image+lo||
           table-(image+lo)>length||length-(table-(image+lo))<20u)continue;
        const unsigned char *jt=code+(table-(image+lo));
        DWORD last=at+23u;
        unsigned valid=1;
        for(unsigned n=0;n<5;n++){
            DWORD dest=sc_game_u32(jt+n*4);
            if(dest<=last||dest>=table||(n==0&&dest!=at+24u)){valid=0;break;}
            last=dest;
        }
        if(!valid)continue;
        DWORD brief=sc_game_u32(jt+4);
        if(table-brief<11u)continue;
        const unsigned char *b=code+(brief-(image+lo));
        if(b[0]!=0xe8||b[5]!=0x50||b[6]!=0xe8)continue;
        if(state<image||(state&3u)||!sc_game_range(base,size,state-image,4))return NULL;
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((void*)(uintptr_t)state,&m,sizeof(m))!=sizeof(m)||
           m.Type!=MEM_IMAGE||(m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY))return NULL;
        if(matches&&found!=state)return NULL;
        found=state;++matches;
    }
    return matches==3u?(const volatile DWORD*)(uintptr_t)found:NULL;
}
/* Original options temporarily select mode 2 (mouse) and save the old
 * mode. Independently confirm the same variable in the native poll gate.
 * Both observed executables use mode 1 for the WinMM joystick. */
static volatile DWORD *sc_find_game_control_mode(unsigned char *base){
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return NULL;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32))return NULL;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    DWORD sections=(DWORD)dos->e_lfanew+4u+sizeof(IMAGE_FILE_HEADER)+nt->FileHeader.SizeOfOptionalHeader;
    IMAGE_SECTION_HEADER *first=sc_game_range(base,4096,sections,sizeof(*first));
    if(!first||!(first->Characteristics&IMAGE_SCN_CNT_CODE)||
       !(first->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
       first->VirtualAddress!=nt->OptionalHeader.BaseOfCode)return NULL;
    DWORD lo=first->VirtualAddress,length=first->Misc.VirtualSize;
    if(size<4096||size>32u*1024u*1024u||length<32u||length>0x200000u)return NULL;
    const unsigned char *code=sc_game_range(base,size,lo,length);
    if(!code)return NULL;
    DWORD mode=0,image=(DWORD)(uintptr_t)base;
    unsigned options=0,poll=0;
    for(DWORD i=0;i<=length-20u;i++){
        const unsigned char *p=code+i;
        if(p[0]==0xa1&&p[5]==0xc7&&p[6]==0x05&&sc_game_u32(p+1)==sc_game_u32(p+7)&&
           sc_game_u32(p+11)==2u&&p[15]==0xa3){
            if(options++)return NULL;
            mode=sc_game_u32(p+1);
        }
    }
    if(options!=1||mode<image||(mode&3u)||!sc_game_range(base,size,mode-image,4))return NULL;
    MEMORY_BASIC_INFORMATION m;
    if(VirtualQuery((void*)(uintptr_t)mode,&m,sizeof(m))!=sizeof(m)||
       m.Type!=MEM_IMAGE||(m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY))return NULL;
    for(DWORD i=0;i<=length-40u;i++){
        const unsigned char *p=code+i;
        unsigned n=0;
        if(p[0]==0xa1&&sc_game_u32(p+1)==mode&&p[5]==0x83&&p[6]==0xf8&&p[7]==1)n=8;
        else if(p[0]==0x83&&p[1]==0x3d&&sc_game_u32(p+2)==mode&&p[6]==1)n=7;
        if(!n||p[n]!=0x0f||p[n+1]!=0x85)continue;
        p+=n+6u;
        if(p[0]!=0x8d||p[1]!=0x44||p[2]!=0x24||p[4]!=0x50||
           p[5]!=0x68||p[10]!=0x68||(p[15]!=0x53&&p[15]!=0x57)||p[16]!=0xe8)continue;
        DWORD call=image+lo+i+n+6u+21u+sc_game_u32(p+17);
        if(call<image+lo||call-(image+lo)>length||length-(call-(image+lo))<40u)continue;
        const unsigned char *f=code+call-(image+lo);
        /* JOYINFOEX size 0x34 and active-poll flags 0x83 in the callee. */
        unsigned has_size=0,has_flags=0;
        for(unsigned j=0;j<36u;j++){
            DWORD v=sc_game_u32(f+j);
            has_size|=v==0x34;has_flags|=v==0x83;
        }
        if(has_size&&has_flags)++poll;
    }
    return poll==1?(volatile DWORD*)(uintptr_t)mode:NULL;
}
/* Original submenu cleanup sets the selection to -1 (root), then
 * dispatches the remaining 0..6 submenu states through a seven-way table.
 * Both observed editions use this exact instruction shape. Read only. */
static const volatile DWORD *sc_find_game_submenu(unsigned char *base){
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return NULL;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32))return NULL;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    DWORD sections=(DWORD)dos->e_lfanew+4u+sizeof(IMAGE_FILE_HEADER)+nt->FileHeader.SizeOfOptionalHeader;
    IMAGE_SECTION_HEADER *first=sc_game_range(base,4096,sections,sizeof(*first));
    if(!first||!(first->Characteristics&IMAGE_SCN_CNT_CODE)||
       !(first->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
       first->VirtualAddress!=nt->OptionalHeader.BaseOfCode)return NULL;
    DWORD lo=first->VirtualAddress,length=first->Misc.VirtualSize;
    if(size<4096||size>32u*1024u*1024u||length<31u||length>0x200000u)return NULL;
    const unsigned char *code=sc_game_range(base,size,lo,length);
    if(!code)return NULL;
    DWORD image=(DWORD)(uintptr_t)base,found=0;
    for(DWORD i=0;i<=length-31u;i++){
        const unsigned char *p=code+i;
        if(p[0]!=0xc7||p[1]!=0x05||sc_game_u32(p+6)!=0xffffffffu||
           p[10]!=0xa1||sc_game_u32(p+2)!=sc_game_u32(p+11)||
           p[15]!=0x83||p[16]!=0xf8||p[17]!=6||p[18]!=0x0f||p[19]!=0x87||
           p[24]!=0xff||p[25]!=0x24||p[26]!=0x85)continue;
        DWORD state=sc_game_u32(p+2),table=sc_game_u32(p+27);
        if(table<image+lo||table-(image+lo)>length||length-(table-(image+lo))<28u)continue;
        const unsigned char *jt=code+table-(image+lo);
        unsigned valid=1;
        for(unsigned n=0;n<7;n++){
            DWORD dest=sc_game_u32(jt+n*4);
            if(dest<image+lo+i+31u||dest>=table){valid=0;break;}
        }
        if(!valid)continue;
        if(found||state<image||(state&3u)||!sc_game_range(base,size,state-image,4))return NULL;
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((void*)(uintptr_t)state,&m,sizeof(m))!=sizeof(m)||
           m.Type!=MEM_IMAGE||(m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY))return NULL;
        found=state;
    }
    return (const volatile DWORD*)(uintptr_t)found;
}
/* Read-only native controls-menu probe. Match the options-entry
 * initialization only after the actual input mode has independently
 * been verified against the joystick poll. Never infer menu addresses
 * from the renderer, language, or controller connection. */
typedef struct {
    const volatile DWORD *device,*page,*row;
} ScControlsMenu;
static int sc_controls_menu_operands(const unsigned char *p,DWORD mode,DWORD *device,DWORD *page,DWORD *row){
    if(p[0]!=0xa1||sc_game_u32(p+1)!=mode||p[5]!=0xc7||p[6]!=0x05||
       sc_game_u32(p+7)!=mode||sc_game_u32(p+11)!=2u||p[15]!=0xa3||
       p[20]!=0x33||p[21]!=0xc0||p[22]!=0xa3||p[27]!=0xa3||
       p[32]!=0xe8)return 0;
    DWORD d=sc_game_u32(p+16),a=sc_game_u32(p+23),r=sc_game_u32(p+28);
    if((d&3u)||a<=d||a-d!=0x1cu||r<=a||r-a!=4u||mode==d||mode==a||mode==r)return 0;
    *device=d;*page=a;*row=r;
    return 1;
}
static ScControlsMenu sc_find_controls_menu(unsigned char *base,const volatile DWORD *mode){
    ScControlsMenu result={0};
    if(!base||!mode)return result;
    IMAGE_DOS_HEADER *dos=sc_game_range(base,4096,0,sizeof(*dos));
    if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<64||
       dos->e_lfanew>4096-(LONG)sizeof(IMAGE_NT_HEADERS32))return result;
    IMAGE_NT_HEADERS32 *nt=sc_game_range(base,4096,(DWORD)dos->e_lfanew,sizeof(*nt));
    if(!nt||nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32))return result;
    DWORD size=nt->OptionalHeader.SizeOfImage;
    DWORD sections=(DWORD)dos->e_lfanew+4u+sizeof(IMAGE_FILE_HEADER)+nt->FileHeader.SizeOfOptionalHeader;
    IMAGE_SECTION_HEADER *first=sc_game_range(base,4096,sections,sizeof(*first));
    if(!first||!(first->Characteristics&IMAGE_SCN_CNT_CODE)||
       !(first->Characteristics&IMAGE_SCN_MEM_EXECUTE)||
       first->VirtualAddress!=nt->OptionalHeader.BaseOfCode)return result;
    DWORD lo=first->VirtualAddress,length=first->Misc.VirtualSize;
    if(size<4096||size>32u*1024u*1024u||length<37u||length>0x200000u)return result;
    const unsigned char *code=sc_game_range(base,size,lo,length);
    if(!code)return result;
    DWORD image=(DWORD)(uintptr_t)base;
    for(DWORD i=0;i<=length-37u;i++){
        DWORD device,page,row;
        if(!sc_controls_menu_operands(code+i,(DWORD)(uintptr_t)mode,&device,&page,&row))continue;
        if(result.device||device<image||!sc_game_range(base,size,device-image,0x24u))
            return (ScControlsMenu){0};
        MEMORY_BASIC_INFORMATION m;
        if(VirtualQuery((void*)(uintptr_t)device,&m,sizeof(m))!=sizeof(m)||
           m.Type!=MEM_IMAGE||(m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY))
            return (ScControlsMenu){0};
        result=(ScControlsMenu){(const volatile DWORD*)(uintptr_t)device,
            (const volatile DWORD*)(uintptr_t)page,(const volatile DWORD*)(uintptr_t)row};
    }
    return result;
}
/* All selected slots must occupy one ordinary data page. Check every
 * original pointer, restore protection and roll back on failure. Only
 * the game input thread changes its own executable's imports. */
static int sc_change_game_slots(ScWinmmBinding *b,unsigned count,int install){
    if(!b||!count||count>3u)return 0;
    uintptr_t lo=(uintptr_t)b->slot[0],hi=lo;
    for(unsigned i=0;i<count;i++){
        if(!b->slot[i]||((uintptr_t)b->slot[i]&3u)||
           *b->slot[i]!=(install?b->original[i]:b->replacement[i]))return 0;
        uintptr_t p=(uintptr_t)b->slot[i];
        if(p<lo)lo=p;
        if(p>hi)hi=p;
    }
    if((lo>>12)!=(hi>>12))return 0;
    MEMORY_BASIC_INFORMATION m;
    SIZE_T length=hi-lo+sizeof(DWORD);
    if(VirtualQuery((void*)lo,&m,sizeof(m))!=sizeof(m)||m.State!=MEM_COMMIT||
       m.Type!=MEM_IMAGE||(m.Protect&PAGE_GUARD)||
       (m.Protect!=PAGE_READONLY&&m.Protect!=PAGE_READWRITE&&m.Protect!=PAGE_WRITECOPY))return 0;
    DWORD old,ignored;
    if(!VirtualProtect((void*)lo,length,PAGE_READWRITE,&old))return 0;
    for(unsigned i=0;i<count;i++)*b->slot[i]=install?b->replacement[i]:b->original[i];
    if(VirtualProtect((void*)lo,length,old,&ignored))return 1;
    for(unsigned i=0;i<count;i++)*b->slot[i]=install?b->original[i]:b->replacement[i];
    (void)VirtualProtect((void*)lo,length,old,&ignored);
    return 0;
}
static int sc_change_game_winmm(ScWinmmBinding *b,int install){
    return sc_change_game_slots(b,3,install);
}
#endif

/* Optional CPU affinity and display helper for a selected sibling EXE. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
typedef struct { DWORD pid; HWND hwnd; } Target;
static BOOL CALLBACK find_game(HWND h, LPARAM ptr) {
    Target *t=(Target*)ptr;
    DWORD owner=0;
    GetWindowThreadProcessId(h,&owner);
    RECT r;
    if(owner==t->pid && IsWindowVisible(h) && !IsIconic(h) &&
       !GetWindow(h,GW_OWNER) && GetClientRect(h,&r) && r.right>=640 && r.bottom>=400){
        t->hwnd=h;
        return FALSE;
    }
    return TRUE;
}
// Only the launched instance is eligible. Never force focus, topmost, a
// display-mode change or a replacement for the game's own rendering size.
static BOOL fit_game(DWORD pid){
    Target t={pid,NULL};
    EnumWindows(find_game,(LPARAM)&t);
    HWND h=t.hwnd;
    if(!h)return FALSE;
    MONITORINFO m={0};m.cbSize=sizeof(m);
    RECT before,r;
    if(!GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&m)||!GetClientRect(h,&before))return FALSE;
    int w=m.rcMonitor.right-m.rcMonitor.left, height=m.rcMonitor.bottom-m.rcMonitor.top;
    if(before.right>w+8||before.bottom>height+8)return FALSE;
    LONG style=GetWindowLongW(h,GWL_STYLE);
    if(!style)return FALSE;
    LONG wanted=(style&~WS_OVERLAPPEDWINDOW)|WS_POPUP;
    if(wanted!=style&&!SetWindowLongW(h,GWL_STYLE,wanted))return FALSE;
    if(!SetWindowPos(h,NULL,m.rcMonitor.left,m.rcMonitor.top,w,height,
        SWP_FRAMECHANGED|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE)){
        if(wanted!=style)SetWindowLongW(h,GWL_STYLE,style);
        return FALSE;
    }
    if(!GetClientRect(h,&r))return FALSE;
    fprintf(stderr,"Vela display: %ldx%ld -> %ldx%ld, monitor %dx%d at %ld,%ld, style %lx\n",
       before.right,before.bottom,r.right,r.bottom,w,height,m.rcMonitor.left,m.rcMonitor.top,(unsigned long)GetWindowLongW(h,GWL_STYLE));
    fflush(stderr);
    return r.right==w && r.bottom==height;
}

// Serialize each argument for CommandLineToArgvW, including empty strings
// and trailing backslashes. No shell or script interpreter is involved.
static BOOL addArg(WCHAR *cmd,size_t *length,const WCHAR *arg) {
    size_t n=*length;
    if(n+4+2*wcslen(arg)>=32767)return FALSE;
    if(n)cmd[n++]=L' ';
    cmd[n++]=L'"';
    while(*arg){
        size_t count=0;
        while(*arg==L'\\'){count++;arg++;}
        if(!*arg||*arg==L'"')count*=2;
        while(count){cmd[n++]=L'\\';count--;}
        if(*arg==L'"')cmd[n++]=L'\\';
        if(*arg)cmd[n++]=*arg++;
    }
    cmd[n++]=L'"';cmd[n]=0;*length=n;return TRUE;
}
int wmain(int argc,WCHAR **argv){
    if(argc<4)return 2;
    WCHAR *end=NULL;
    long cores=wcstol(argv[1],&end,10);
    BOOL display=!wcscmp(argv[2],L"display");
    const WCHAR *exe=argv[3],*ext=wcsrchr(exe,L'.');
    if(*end||cores<1||cores>32||(!display&&wcscmp(argv[2],L"native"))||
       wcspbrk(exe,L":/\\\"")||!ext||ext==exe||_wcsicmp(ext,L".exe"))return 2;
    static WCHAR path[32768],cmd[32768];
    DWORD count=GetFullPathNameW(exe,32768,path,NULL);
    if(!count||count>=32768||GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES)return 5;
    size_t n=0;
    if(!addArg(cmd,&n,exe))return 2;
    BOOL borderless=FALSE,windowed=FALSE;
    for(int i=4;i<argc;i++){
        if(display&&!_wcsicmp(argv[i],L"Borderless"))windowed=borderless=TRUE;
        else if(display&&!_wcsicmp(argv[i],L"Windowed")){windowed=TRUE;borderless=FALSE;}
        else if(display&&!_wcsicmp(argv[i],L"Fullscreen"))windowed=borderless=FALSE;
        else if(!addArg(cmd,&n,argv[i]))return 2;
    }
    if(windowed&&!addArg(cmd,&n,L"Windowed"))return 2;
    DWORD_PTR mask=0,system=0,limited=0;
    if(!GetProcessAffinityMask(GetCurrentProcess(),&mask,&system))return 3;
    for(unsigned i=0;i<sizeof(DWORD_PTR)*8&&cores>0;i++){
        DWORD_PTR bit=(DWORD_PTR)1<<i;
        if(mask&bit){limited|=bit;cores--;}
    }
    if(!limited||!SetProcessAffinityMask(GetCurrentProcess(),limited))return 4;
    STARTUPINFOW si={0};PROCESS_INFORMATION proc={0};si.cb=sizeof(si);
    if(!CreateProcessW(path,cmd,NULL,NULL,TRUE,0,NULL,NULL,&si,&proc)){
        fprintf(stderr,"VelaRun: CreateProcess error %lu\n",GetLastError());return 6;
    }
    CloseHandle(proc.hThread);
    DWORD_PTR child=0;
    if(GetProcessAffinityMask(proc.hProcess,&child,&system))
        fprintf(stderr,"VelaRun CPU mask: %lx\n",(unsigned long)child);
    if(borderless){
        for(int i=0;i<400 && WaitForSingleObject(proc.hProcess,i<300?10:100)==WAIT_TIMEOUT;i++)
            if(fit_game(proc.dwProcessId))break;
    }
    WaitForSingleObject(proc.hProcess,INFINITE);
    DWORD rc=1;GetExitCodeProcess(proc.hProcess,&rc);
    fprintf(stderr,"VelaRun exit code: 0x%08lx\n",rc);
    CloseHandle(proc.hProcess);
    return (int)rc;
}

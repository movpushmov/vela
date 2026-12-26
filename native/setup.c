// Preserve the raw command line syntax of Inno and NSIS even with spaces.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include "Picker.inc"
static int absolute(const wchar_t *p){
    return p && (p[0]==L'Z'||p[0]==L'C') && p[1]==L':' && p[2]==L'\\'
        && p[3] && !wcspbrk(p,L"\"\r\n");
}
static BOOL appendArg(WCHAR *cmd,const WCHAR *s){
    size_t i=wcslen(cmd);
    if(i+2*wcslen(s)+4>32767)return FALSE;
    if(i)cmd[i++]=L' ';
    cmd[i++]=L'"';
    for(;;){
        size_t slashes=0;while(*s==L'\\'){slashes++;s++;}
        if(!*s||*s==L'"')slashes*=2;
        while(slashes--)cmd[i++]=L'\\';
        if(!*s)break;
        if(*s==L'"')cmd[i++]=L'\\';
        cmd[i++]=*s++;
    }
    cmd[i++]=L'"';cmd[i]=0;return TRUE;
}
static HANDLE inherited(HANDLE src){
    HANDLE out=NULL,self=GetCurrentProcess();
    return DuplicateHandle(self,src,self,&out,0,TRUE,DUPLICATE_SAME_ACCESS)?out:NULL;
}
// The client can launch a game from a Steam or Epic process that predates
// Vela. Bind the picker to one exact executable in this Wine prefix only.
static BOOL sameProgram(const WCHAR *expected,const WCHAR *actual){
    if(!wcscmp(expected,actual))return TRUE;
    // C: and Z: can be two names for the same file.
    BY_HANDLE_FILE_INFORMATION info[2];const WCHAR *paths[]={expected,actual};
    for(int i=0;i<2;i++){
        HANDLE f=CreateFileW(paths[i],FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                             NULL,OPEN_EXISTING,0,NULL);
        if(f==INVALID_HANDLE_VALUE)return FALSE;
        BOOL ok=GetFileInformationByHandle(f,&info[i]);CloseHandle(f);
        if(!ok||(!info[i].nFileIndexHigh&&!info[i].nFileIndexLow))return FALSE;
    }
    return info[0].dwVolumeSerialNumber==info[1].dwVolumeSerialNumber&&
           info[0].nFileIndexHigh==info[1].nFileIndexHigh&&info[0].nFileIndexLow==info[1].nFileIndexLow;
}
static HANDLE findProgram(const WCHAR *path){
    const WCHAR *name=wcsrchr(path,L'\\');if(!name||!*++name)return NULL;
    HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0),match=NULL;
    if(list==INVALID_HANDLE_VALUE)return NULL;
    PROCESSENTRY32W entry={0};entry.dwSize=sizeof(entry);
    if(Process32FirstW(list,&entry))do{
        if(_wcsicmp(entry.szExeFile,name)||entry.th32ProcessID==GetCurrentProcessId())continue;
        HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,entry.th32ProcessID);
        if(!h)continue;
        WCHAR image[4096];DWORD capacity=4096;
        if(!QueryFullProcessImageNameW(h,0,image,&capacity)||!sameProgram(path,image)){
            CloseHandle(h);continue;
        }
        if(match){CloseHandle(match);CloseHandle(h);match=NULL;break;}
        match=h;
    }while(Process32NextW(list,&entry));
    CloseHandle(list);return match;
}
static void startPicker(DWORD pid){
    rootPid=pid;
    HANDLE worker=CreateThread(NULL,0,watchDialogs,NULL,0,NULL);
    if(worker)CloseHandle(worker);
}
// A short-lived program can exit before this helper reaches wmain. Read
// parent disconnects even while no dialog is waiting for a response.
// Only a follow helper uses this channel. An installer owns its child.
static DWORD WINAPI relayReplies(void *writer){
    HANDLE channel=GetStdHandle(STD_INPUT_HANDLE);
    char data[4096];
    DWORD count;
    while(ReadFile(channel,data,sizeof(data),&count,NULL)&&count){
        for(DWORD i=0;i<count;){
            DWORD n=0;
            if(!WriteFile(writer,data+i,count-i,&n,NULL)||!n)goto done;
            i+=n;
        }
    }
done:
    CloseHandle(writer);
    return 0;
}
static int followProgram(const WCHAR *exe){
    HANDLE writer;
    toMac=GetStdHandle(STD_OUTPUT_HANDLE);
    if(!CreatePipe(&fromMac,&writer,NULL,8192))return (int)GetLastError();
    HANDLE relay=CreateThread(NULL,0,relayReplies,writer,0,NULL);
    if(!relay)return (int)GetLastError();
    HANDLE game=NULL;
    for(int i=0;i<32&&!game;i++){
        game=findProgram(exe);
        if(!game&&WaitForSingleObject(relay,125)==WAIT_OBJECT_0)return 0;
    }
    if(!game)return ERROR_NOT_FOUND;
    if(WaitForSingleObject(relay,0)!=WAIT_OBJECT_0){
        startPicker(GetProcessId(game));
        HANDLE handles[]={game,relay};
        if(WaitForMultipleObjects(2,handles,FALSE,INFINITE)==WAIT_OBJECT_0+1)
            Sleep(250); // let an unanswered dialog restore its Wine window
    }
    CloseHandle(game);CloseHandle(relay);
    return 0;
}
int wmain(int argc,wchar_t **argv){
    clientFolders=argc>1&&!wcscmp(argv[1],L"storefolders");
    foldersOnly=clientFolders||(argc>1&&!wcscmp(argv[1],L"folders"));
    BOOL panels=foldersOnly||(argc>1&&!wcscmp(argv[1],L"panels"));
    if(panels){argv++;argc--;}
    if(argc<3)return 87;
    BOOL msi=!wcscmp(argv[1],L"msi");
    WCHAR system[MAX_PATH]={0},*exe=argv[2];
    if(msi){
        UINT n=GetSystemDirectoryW(system,MAX_PATH);
        if(!n||n>MAX_PATH-16||argc<4||wcscmp(argv[2],L"/i")||!absolute(argv[3]))return 87;
        wcscat(system,L"\\msiexec.exe");exe=system;
    }
    size_t n=wcslen(exe);
    if(!absolute(exe)||n<5||_wcsicmp(exe+n-4,L".exe"))return 87;
    if(panels&&!wcscmp(argv[1],L"follow")&&argc==3)return followProgram(exe);
    static WCHAR cmd[32768];
    if(msi||!wcscmp(argv[1],L"plain")){
        if(!appendArg(cmd,exe))return 87;
        for(int i=msi?2:3;i<argc;i++)if(!appendArg(cmd,argv[i]))return 87;
    }else{
        if(argc!=4||!absolute(argv[3])||n+wcslen(argv[3])+24>32767)return 87;
        const WCHAR *fmt=!wcscmp(argv[1],L"inno") ? L"\"%ls\" /DIR=\"%ls\"" :
                         !wcscmp(argv[1],L"nsis") ? L"\"%ls\" /D=%ls" : NULL;
        if(!fmt||swprintf(cmd,32768,fmt,exe,argv[3])<0)return 87;
    }
    STARTUPINFOW si={0}; PROCESS_INFORMATION pi={0};si.cb=sizeof(si);
    if(panels){
        fromMac=GetStdHandle(STD_INPUT_HANDLE);toMac=GetStdHandle(STD_OUTPUT_HANDLE);
        SetHandleInformation(fromMac,HANDLE_FLAG_INHERIT,0);SetHandleInformation(toMac,HANDLE_FLAG_INHERIT,0);
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdOutput=si.hStdError=inherited(GetStdHandle(STD_ERROR_HANDLE));
        SECURITY_ATTRIBUTES attrs={sizeof(attrs),NULL,TRUE};
        si.hStdInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&attrs,OPEN_EXISTING,0,NULL);
    }
    if(!CreateProcessW(exe,cmd,NULL,NULL,TRUE,0,NULL,NULL,&si,&pi)){
        DWORD err=GetLastError();fprintf(stderr,"Vela Setup: CreateProcessW failed (%lu)\n",err);return (int)err;
    }
    CloseHandle(pi.hThread);
    if(panels)startPicker(pi.dwProcessId);
    DWORD status=1;
    if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&status);
    CloseHandle(pi.hProcess);return (int)status;
}

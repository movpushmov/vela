// Only creates an Explorer window for an existing lab directory and
// checks whether Vela closed it. Never touches any other Explorer window.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdio.h>
static HWND ownWindow(DWORD pid){
    HWND w=NULL;
    while((w=FindWindowExW(NULL,w,L"ExplorerWClass",NULL))){
        DWORD id=0;GetWindowThreadProcessId(w,&id);
        if(id==pid&&IsWindowVisible(w))return w;
    }
    return NULL;
}
static int exercise(WCHAR mode,const WCHAR *path){
    HANDLE child=NULL;
    if(mode=='S'||mode=='F'){
        SHELLEXECUTEINFOW info={0};info.cbSize=sizeof(info);
        info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_FLAG_NO_UI;
        info.lpFile=path;info.lpVerb=L"open";info.nShow=SW_SHOWDEFAULT;
        if(!ShellExecuteExW(&info)||!info.hProcess)return 41;
        child=info.hProcess;
    }else{
        WCHAR line[2048];
        swprintf(line,2048,L"explorer.exe %ls\"%ls\"",mode=='X'?L"/select,":L"",path);
        STARTUPINFOW si={0};si.cb=sizeof(si);PROCESS_INFORMATION pi={0};
        if(!CreateProcessW(NULL,line,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi))return 42;
        child=pi.hProcess;CloseHandle(pi.hThread);
    }
    DWORD pid=GetProcessId(child);
    BOOL exited=WaitForSingleObject(child,mode=='F'?1800:4800)==WAIT_OBJECT_0;
    HWND w=ownWindow(pid);
    if(w){PostMessageW(w,WM_CLOSE,0,0);WaitForSingleObject(child,1500);}
    CloseHandle(child);
    fprintf(stderr,"Explorer %c exited=%d visible=%d\n",(char)mode,exited,w!=NULL);
    if(mode=='F')return !exited&&w?0:43;
    return exited&&!w?0:44;
}
int wmain(int argc,WCHAR **argv){
    if(argc!=3||!wcsstr(argv[2],L"Vela Folder Test"))return 40;
    CoInitialize(NULL);
    int result=exercise(argv[1][0],argv[2]);CoUninitialize();return result;
}

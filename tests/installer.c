// Test-only offline Windows fixtures. No actual third-party installer runs.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
static int put(const wchar_t *path, const wchar_t *file){
    wchar_t out[2048]={0},src[2048]={0};
    if(!GetModuleFileNameW(NULL,src,2048)||swprintf(out,2048,L"%ls\\%ls",path,file)<0)return 20;
    return CopyFileW(src,out,FALSE)?0:21;
}
int wmain(int argc,wchar_t **argv){
    const wchar_t *line=GetCommandLineW();
#if MODE == 1
    puts("Inno Setup");
    if(argc!=2||wcsncmp(argv[1],L"/DIR=",5)||!wcsstr(line,L" /DIR=\""))return 11;
    const wchar_t *folder=argv[1]+5;
#elif MODE == 2
    puts("NullsoftInst");
    const wchar_t *arg=wcsstr(line,L" /D=");
    if(!arg||wcschr(arg+4,L'\"'))return 12;
    const wchar_t *folder=arg+4;
#elif MODE == 3
    const wchar_t *folder=L"C:\\Program Files (x86)\\Vela Actual";
    CreateDirectoryW(folder,NULL);
    if(put(folder,L"unins000.exe"))return 13;
    if(put(folder,L"Launcher.exe"))return 14;
    return put(folder,L"Game.exe");
#else
    return 5;
#endif
#if MODE == 1 || MODE == 2
    if(!wcsstr(folder,L"InstallerLab\\")||!wcsstr(folder,L"Тест игры"))return 17;
    return put(folder,L"Game.exe");
#endif
}

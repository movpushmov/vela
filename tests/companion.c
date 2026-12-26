// The tools have no dependencies on the game EXE. A named event can only be
// opened by processes running on the same Wine server. Files prove the cwd.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#ifndef TOOL
int main(int argc,char **argv){
#ifdef CHILD
    char flag[8]={0};
    if(argc!=3||lstrcmpA(argv[1],"game-only")||lstrcmpA(argv[2],"two words")||!GetEnvironmentVariableA("FEX_STRICTINPROCESSSPLITLOCKS",flag,sizeof(flag))||lstrcmpA(flag,"1"))return 16;
    if(!GetEnvironmentVariableA("WINEMSYNC",flag,sizeof(flag))||lstrcmpA(flag,"1"))return 17;
    if(!GetEnvironmentVariableA("FEX_X87REDUCEDPRECISION",flag,sizeof(flag))||lstrcmpA(flag,"1"))return 18;
    fprintf(stderr,"Child process with strict FEX locks\n");
#else
    if(argc!=2||lstrcmpA(argv[1],"game-only"))return 15;
#endif
    HANDLE a=CreateEventW(NULL,TRUE,FALSE,L"Vela-Lab-Companion-A");
    HANDLE b=CreateEventW(NULL,TRUE,FALSE,L"Vela-Lab-Companion-B");
    HANDLE both[]={a,b};
    DWORD w=WaitForMultipleObjects(2,both,TRUE,20000);
    fprintf(stderr,"Companion rendezvous %lu\n",w);
    Sleep(900);
    return w==WAIT_OBJECT_0?0:14;
}
#else
int main(int argc,char **argv){
    if(TOOL==1){
        if(argc!=3||lstrcmpA(argv[1],"--test")||lstrcmpA(argv[2],"two words"))return 9;
    }else if(argc!=1)return 9;
    if(GetEnvironmentVariableA("DXVK_FRAME_RATE",NULL,0)||GetEnvironmentVariableA("MTL_HUD_LOG_ENABLED",NULL,0))return 10;
    HANDLE event=NULL;
    for(int i=0;i<120&&!event;i++){
        event=OpenEventW(EVENT_MODIFY_STATE,FALSE,TOOL==1?L"Vela-Lab-Companion-A":L"Vela-Lab-Companion-B");
        if(!event)Sleep(100);
    }
    if(!event)return 11;
    HANDLE result=CreateFileW(TOOL==1?L"auto.ok":L"manual.ok",GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
    if(result==INVALID_HANDLE_VALUE)return 12;
    CloseHandle(result);
    if(!SetEvent(event))return 13;
    Sleep(700);return 0;
}
#endif

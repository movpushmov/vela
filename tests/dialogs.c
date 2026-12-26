// Exercises Wine controls only in this fixture. No real installer is run.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <dlgs.h>
#include <stdio.h>
#include <wchar.h>
static HWND widget(HWND w,const WCHAR *cls,int id,const WCHAR *text){
    return CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE,0,0,110,28,w,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
}
static BOOL registerAs(const WCHAR *name,const WCHAR *base){
    WNDCLASSW wc={0};
    if(base){if(!GetClassInfoW(NULL,base,&wc))return FALSE;}
    else wc.lpfnWndProc=DefWindowProcW;
    wc.hInstance=GetModuleHandleW(NULL);wc.lpszClassName=name;return RegisterClassW(&wc)!=0;
}
static void pump(DWORD time){
    MSG m;DWORD end=GetTickCount()+time;
    while((LONG)(end-GetTickCount())>0){
        while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
        Sleep(5);
    }
}
static int synthetic(int mode,const WCHAR *expected){
    BOOL inno=mode==3;
    HWND page=NULL;
    if(mode==4){
        page=CreateWindowExW(0,L"#32770",L"Installer",WS_POPUP,0,0,360,200,NULL,NULL,GetModuleHandleW(NULL),NULL);
        widget(page,L"Edit",1019,L"C:\\Test");widget(page,L"Button",1001,L"Browse");
    }
    HWND w=CreateWindowExW(0,inno?L"TSelectFolderForm":L"#32770",L"Vela lab",WS_POPUP,0,0,360,200,page,NULL,GetModuleHandleW(NULL),NULL);
    if(!w)return 31;
    const WCHAR *button=inno?L"TNewButton":L"Button";
    HWND ok=widget(w,button,IDOK,inno?L"OK":mode==1?L"&Save":mode==2?L"Выбрать папку":L"&Open");
    widget(w,button,IDCANCEL,L"Cancel");
    HWND edit=NULL;
    if(mode==4){
        widget(w,L"SysTreeView32",0x3741,L"");widget(w,L"Static",0x3742,L"");
        edit=GetDlgItem(page,1019);
    }else{
        edit=widget(w,inno?L"TNewPathEdit":L"Edit",edt1,mode==1?L"Мой файл.txt":L"");
        if(!inno){
            widget(w,L"ComboBox",cmb1,L"");widget(w,L"Static",stc2,L"");widget(w,L"Static",stc3,L"");
            if(mode==2){widget(w,L"Button",psh1,L"");widget(w,L"Button",pshHelp,L"");}
            else if(mode!=7)widget(w,L"ComboBox",cmb2,L"");
        }
    }
    if(!ok||!edit)return 32;
    DWORD stop=GetTickCount()+(mode>=6?750:4500);int event=0;
    while((LONG)(stop-GetTickCount())>0){
        MSG m;
        while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)){
            if(m.hwnd==w&&m.message==WM_COMMAND){event=LOWORD(m.wParam);break;}
            if(inno&&m.hwnd==ok&&m.message==BM_CLICK){event=IDOK;break;}
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        if(event)break;
        Sleep(5);
    }
    if(mode==4){DestroyWindow(w);pump(300);}
    WCHAR value[1024];GetWindowTextW(edit,value,1024);
    if(mode!=4)DestroyWindow(w);
    if(page)DestroyWindow(page);
    fprintf(stderr,"Synthetic %d event %d\n",mode,event);
    if(mode>=6)return event||value[0]?33:0;
    if(event!=(mode==5||mode==4?IDCANCEL:IDOK))return 40+mode;
    if(mode!=5&&wcscmp(value,expected))return 50+mode;
    return 0;
}
static BOOL CALLBACK diagnostics(HWND h,LPARAM unused){
    (void)unused;
    char cls[64],text[96]="";
    GetClassNameA(h,cls,64);int id=GetDlgCtrlID(h);
    if(id==IDOK)GetWindowTextA(h,text,96);
    fprintf(stderr,"Fixture %04x %s %s\n",id,cls,text);return TRUE;
}
static void CALLBACK liveTimeout(HWND w,UINT msg,UINT_PTR id,DWORD ticks){
    (void)w;(void)msg;(void)ticks;KillTimer(NULL,id);
    HWND active=GetActiveWindow();if(active)EnumChildWindows(active,diagnostics,0);
    fprintf(stderr,"Fixture focus=%d\n",active && active==GetForegroundWindow());
    ExitProcess(67);
}
static int live(int mode,const WCHAR *expected){
    WCHAR path[1024]={0};OPENFILENAMEW info={0};info.lStructSize=sizeof(info);
    info.lpstrFile=path;info.nMaxFile=1024;info.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR;
    info.lpstrTitle=L"Vela · Тест диалога";
    if(mode==6){
        HWND owner=CreateWindowExW(0,L"#32770",L"Installer",WS_POPUP,0,0,360,200,NULL,NULL,GetModuleHandleW(NULL),NULL);
        HWND page=widget(owner,L"#32770",0,L"");
        HWND edit=widget(page,L"Edit",1019,L"C:\\Test");
        widget(page,L"Button",1001,L"Browse");
        BROWSEINFOW browse={0};browse.hwndOwner=page;
        browse.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
        browse.lpszTitle=L"Vela · Тест выбора папки";
        LPITEMIDLIST found=SHBrowseForFolderW(&browse);
        if(found){CoTaskMemFree(found);return 68;}
        pump(450);GetWindowTextW(edit,path,1024);DestroyWindow(owner);
    }else if(mode==0||mode==1||mode==5){
        if(mode==1)wcscpy(path,L"Мой файл.txt");
        BOOL ok=mode==1?GetSaveFileNameW(&info):GetOpenFileNameW(&info);
        if(mode==5)return ok?66:0;
        if(!ok)return 61;
    }else{
        IFileDialog *dlg=NULL;
        if(FAILED(CoCreateInstance(mode==3?&CLSID_FileSaveDialog:&CLSID_FileOpenDialog,NULL,CLSCTX_INPROC_SERVER,&IID_IFileDialog,(void **)&dlg)))return 62;
        if(mode==2)IFileDialog_SetOptions(dlg,FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM);
        if(mode==3)IFileDialog_SetFileName(dlg,L"Мой файл.txt");
        if(mode!=2)IFileDialog_SetTitle(dlg,L"Vela · Тест диалога");
        if(FAILED(IFileDialog_Show(dlg,NULL)))return 63;
        IShellItem *item=NULL;WCHAR *name=NULL;
        if(FAILED(IFileDialog_GetResult(dlg,&item))||FAILED(IShellItem_GetDisplayName(item,SIGDN_FILESYSPATH,&name)))return 64;
        lstrcpynW(path,name,1024);
        CoTaskMemFree(name);IShellItem_Release(item);IFileDialog_Release(dlg);
    }
    return _wcsicmp(path,expected)?65:0;
}
static DWORD WINAPI watchdog(void *unused){(void)unused;Sleep(28000);ExitProcess(99);}
int wmain(int argc,WCHAR **argv){
    if(argc==2&&!wcscmp(argv[1],L"appkit")){
        CoInitialize(NULL);
        SetTimer(NULL,0,9500,liveTimeout);
        int status=live(5,L"");CoUninitialize();return status;
    }
    if(argc!=7||wcscmp(argv[5],L"quotes \" ok")||wcscmp(argv[6],L"ends with \\"))return 30;
    CloseHandle(CreateThread(NULL,0,watchdog,NULL,0,NULL));
    CoInitialize(NULL);InitCommonControls();
    BOOL real=!wcscmp(argv[1],L"live");
    if(!real&&(!registerAs(L"TSelectFolderForm",NULL)||!registerAs(L"TNewButton",L"Button")||!registerAs(L"TNewPathEdit",L"Edit")))return 34;
    for(int i=0;i<(real?7:8);i++){
        const WCHAR *expected=(i==1||(real&&i==3))?argv[3]:(i==2||(real&&i==6)||(!real&&(i==3||i==4)))?argv[4]:argv[2];
        UINT_PTR timeout=real?SetTimer(NULL,0,3900,liveTimeout):0;
        int status=real?live(i,expected):synthetic(i,expected);
        if(timeout)KillTimer(NULL,timeout);
        fprintf(stderr,"Dialog %d result %d\n",i,status);
        if(status)return status;
    }
    CoUninitialize();return 0;
}

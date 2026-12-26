// Narrow, process-local adapter for Wine's common dialog controls.
// No DLLs, hooks or registry changes. A user choice is only ever sent
// back to the very same dialog of the application we started.
#include <tlhelp32.h>
#include <dlgs.h>
typedef struct {
    HWND window,edit,accept,cancel;
    DWORD pid;
    char kind;                 // O open, S save, D directory
    BOOL inno,nsis;
} Picker;
static HANDLE fromMac,toMac;
static DWORD rootPid;
static BOOL clientFolders;
static DWORD ownerPid(HWND w){
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);return pid;
}
static BOOL belongsToLaunch(DWORD pid){
    if(!pid)return FALSE;
    if(pid==rootPid)return TRUE;
    HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(list==INVALID_HANDLE_VALUE)return FALSE;
    PROCESSENTRY32W entry={0};entry.dwSize=sizeof(entry);
    for(int depth=0;pid && depth<8;depth++){
        DWORD parent=0;
        if(Process32FirstW(list,&entry))do{
            if(entry.th32ProcessID==pid){
                // A store can have a separate browser process. Do not claim
                // Explorer requests made by games launched through the client.
                if(clientFolders&&depth>0&&_wcsicmp(entry.szExeFile,L"steamwebhelper.exe")&&
                    _wcsicmp(entry.szExeFile,L"EpicWebHelper.exe"))break;
                parent=entry.th32ParentProcessID;break;
            }
        }while(Process32NextW(list,&entry));
        pid=parent;if(pid==rootPid)break;
    }
    CloseHandle(list);return pid==rootPid;
}
static BOOL isClass(HWND h,const WCHAR *name){
    WCHAR buf[96];return h && GetClassNameW(h,buf,96) && !_wcsicmp(buf,name);
}
static BOOL message(HWND h,UINT id,WPARAM wp,LPARAM lp){
    DWORD_PTR result=0;
    return SendMessageTimeoutW(h,id,wp,lp,SMTO_BLOCK|SMTO_ABORTIFHUNG,400,&result)&&result;
}
static BOOL caption(HWND w,WCHAR *buf,int capacity){
    if(!message(w,WM_GETTEXT,capacity,(LPARAM)buf))return FALSE;
    WCHAR *out=buf;
    for(WCHAR *p=buf;*p;p++)if(*p!=L'&')*out++=*p;
    *out=0;return TRUE;
}
static BOOL labelIs(const WCHAR *label,UINT id){
    static HMODULE lib;
    if(!lib)lib=LoadLibraryExW(L"comdlg32.dll",NULL,LOAD_LIBRARY_AS_DATAFILE|LOAD_LIBRARY_SEARCH_SYSTEM32);
    WCHAR text[96];if(!lib||!LoadStringW(lib,id,text,96))return FALSE;
    return !_wcsicmp(label,text[0]==L'&'?text+1:text);
}
static BOOL editable(HWND h){
    return h && IsWindowEnabled(h) && !(GetWindowLongW(h,GWL_STYLE)&(ES_PASSWORD|ES_READONLY|ES_MULTILINE));
}
static BOOL identify(HWND w,Picker *p){
    *p=(Picker){.window=w,.pid=ownerPid(w)};
    if(!p->pid||!IsWindowEnabled(w))return FALSE;
    WCHAR text[96];
    if(isClass(w,L"TSelectFolderForm")){
        p->inno=TRUE;p->kind='D';
        p->edit=FindWindowExW(w,NULL,L"TNewPathEdit",NULL);
        if(!editable(p->edit))return FALSE;
        for(HWND b=NULL;(b=FindWindowExW(w,b,L"TNewButton",NULL));){
            if(!caption(b,text,96))continue;
            if(!_wcsicmp(text,L"OK")||!_wcsicmp(text,L"ОК"))p->accept=b;
            if(!_wcsicmp(text,L"Cancel")||!_wcsicmp(text,L"Отмена"))p->cancel=b;
        }
        return p->accept && p->cancel;
    }
    if(!isClass(w,L"#32770"))return FALSE;
    p->accept=GetDlgItem(w,IDOK);p->cancel=GetDlgItem(w,IDCANCEL);
    if(!isClass(p->accept,L"Button")||!isClass(p->cancel,L"Button"))return FALSE;
    // SHBrowseForFolder returns the tree selection, ignoring its text box.
    // Only bridge it if we can fill NSIS's destination field on return.
    if(isClass(GetDlgItem(w,0x3741),L"SysTreeView32") && GetDlgItem(w,0x3742)){
        HWND owner=GetWindow(w,GW_OWNER);
        if(!isClass(owner,L"#32770")||ownerPid(owner)!=p->pid)return FALSE;
        HWND page=owner,path=NULL;
        for(;;){
            HWND edit=GetDlgItem(page,1019);
            if(isClass(edit,L"Edit")&&editable(edit)&&ownerPid(edit)==p->pid&&
               isClass(GetDlgItem(page,1001),L"Button")){
                if(path)return FALSE;
                path=edit;
            }
            page=FindWindowExW(owner,page==owner?NULL:page,L"#32770",NULL);
            if(!page)break;
        }
        if(!path)return FALSE;
        p->nsis=TRUE;p->kind='D';p->edit=path;return TRUE;
    }
    BOOL classic=isClass(GetDlgItem(w,cmb2),L"ComboBox");
    BOOL modern=isClass(GetDlgItem(w,psh1),L"Button")&&isClass(GetDlgItem(w,pshHelp),L"Button");
    if((!classic&&!modern)||!isClass(GetDlgItem(w,cmb1),L"ComboBox")||
       !isClass(GetDlgItem(w,stc3),L"Static")||!isClass(GetDlgItem(w,stc2),L"Static"))return FALSE;
    HWND field=GetDlgItem(w,edt1),combo=GetDlgItem(w,cmb13);
    if(isClass(combo,L"ComboBoxEx32") && (GetWindowLongW(combo,GWL_STYLE)&WS_VISIBLE)){
        HWND inner=FindWindowExW(combo,NULL,L"ComboBox",NULL);
        field=inner?FindWindowExW(inner,NULL,L"Edit",NULL):NULL;
    }
    if(!isClass(field,L"Edit")||!editable(field)||!caption(p->accept,text,96))return FALSE;
    p->edit=field;
    // Wine's IFileDialog uses a folder *title* with a generic Open button.
    // A program may supply its own title and hide all file type controls.
    WCHAR title[256]={0};GetWindowTextW(w,title,256);
    BOOL folderTitle=modern&&(labelIs(title,1206)||!_wcsicmp(title,L"Select Folder")||
        !_wcsicmp(title,L"Выбор папки")||!_wcsicmp(title,L"Выбрать папку"));
    if(folderTitle||labelIs(text,1206)||!_wcsicmp(text,L"Select Folder")||!_wcsicmp(text,L"Выбрать папку"))p->kind='D';
    else if(labelIs(text,1201)||labelIs(text,1203)||!_wcsicmp(text,L"Save")||!_wcsicmp(text,L"Сохранить"))p->kind='S';
    else if(!_wcsicmp(text,L"Open")||!_wcsicmp(text,L"Открыть")||labelIs(text,1205))
        p->kind=modern&&!(GetWindowLongW(GetDlgItem(w,cmb1),GWL_STYLE)&WS_VISIBLE)?'B':'O';
    return p->kind!=0;
}
static BOOL sameDialog(const Picker *p){
    Picker current;
    return ownerPid(p->window)==p->pid && identify(p->window,&current)
        && current.kind==p->kind && current.edit==p->edit && current.accept==p->accept
        && current.cancel==p->cancel && ownerPid(p->edit)==p->pid;
}
static BOOL setChoice(HWND edit,const WCHAR *path){
    WCHAR check[1024];
    return message(edit,WM_SETTEXT,0,(LPARAM)path) &&
        message(edit,WM_GETTEXT,1024,(LPARAM)check) && !wcscmp(check,path);
}
static void chooseButton(const Picker *p,BOOL ok){
    HWND button=ok?p->accept:p->cancel;
    if(!IsWindowEnabled(button)||ownerPid(button)!=p->pid)return;
    if(p->inno)PostMessageW(button,BM_CLICK,0,0);
    else PostMessageW(p->window,WM_COMMAND,MAKEWPARAM(ok?IDOK:IDCANCEL,BN_CLICKED),(LPARAM)button);
}
static BOOL askMac(Picker *p,BOOL *hidden){
    char frame[4096]="VLP1:";frame[5]=p->kind;
    int size=6;
    if(p->kind=='S'){
        WCHAR file[512];
        if(message(p->edit,WM_GETTEXT,512,(LPARAM)file)){
            WCHAR *leaf=wcsrchr(file,L'\\');leaf=leaf?leaf+1:file;
            if(!wcspbrk(leaf,L"/:*?\"<>|\r\n"))
                size+=WideCharToMultiByte(CP_UTF8,0,leaf,(int)wcslen(leaf),frame+size,2048,NULL,NULL);
        }
    }
    frame[size++]='\n';DWORD n=0;
    if(!WriteFile(toMac,frame,size,&n,NULL)||n!=(DWORD)size)return FALSE;
    DWORD used=0;
    while(used<sizeof(frame)){
        if(!ReadFile(fromMac,frame+used,sizeof(frame)-used,&n,NULL)||!n)return FALSE;
        used+=n;
        // AppKit explicitly acknowledges presentation. Keep the original
        // visible when Vela can't open a panel or the user disabled it.
        if(used>=2&&frame[0]=='A'&&frame[1]=='\n'){
            if(sameDialog(p)&&IsWindowVisible(p->window))
                *hidden=ShowWindowAsync(p->window,SW_HIDE);
            used-=2;memmove(frame,frame+2,used);
        }
        if(used&&frame[used-1]=='\n')break;
    }
    if(frame[used-1]!='\n'||!sameDialog(p))return TRUE;
    if(frame[0]=='C'){chooseButton(p,FALSE);return TRUE;}
    if(frame[0]!='P'||used<5)return TRUE;
    WCHAR path[1024];int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,frame+1,(int)used-2,path,1023);
    path[count]=0;
    if(count<3||(path[0]!='C'&&path[0]!='Z')||path[1]!=':'||path[2]!='\\'||wcspbrk(path+2,L"\"*\r\n?<>|:"))return TRUE;
    if(p->nsis){
        chooseButton(p,FALSE);
        for(int i=0;i<50&&IsWindow(p->window);i++)Sleep(20);
        if(!IsWindow(p->window)&&ownerPid(p->edit)==p->pid&&editable(p->edit))setChoice(p->edit,path);
    }else if(setChoice(p->edit,path)&&sameDialog(p))chooseButton(p,TRUE);
    return TRUE;
}
#include "Folder.inc"
#ifdef VELA_PANEL_LAB
// Exercise identical controls on an invisible test desktop.
static BOOL CALLBACK labWindow(HWND w,LPARAM result){
    Picker p;
    if(belongsToLaunch(ownerPid(w))&&identify(w,&p)){*(HWND*)result=w;return FALSE;}
    return TRUE;
}
#endif
static DWORD WINAPI watchDialogs(void *unused){
    (void)unused;
    HWND handled=NULL,last=NULL;DWORD previous=0;BOOL ours=FALSE;
    for(;;){
        Sleep(130);
#ifdef VELA_PANEL_LAB
        HWND w=NULL;EnumWindows(labWindow,(LPARAM)&w);
#else
        HWND w=GetForegroundWindow();
#endif
        if(handled&&!IsWindow(handled))handled=NULL;
        if(!w||w==handled)continue;
        BOOL explorer=isClass(w,L"ExplorerWClass");
        if(!explorer&&(foldersOnly||(!isClass(w,L"#32770")&&!isClass(w,L"TSelectFolderForm"))))continue;
        DWORD pid=ownerPid(w);
        if(w!=last||pid!=previous){last=w;previous=pid;ours=belongsToLaunch(pid);}
        if(!ours)continue;
        if(explorer){
            if(!IsWindowVisible(w)||!IsWindowEnabled(w))continue;
            handled=w;
            if(!forwardFolder(w,pid))return 0;
            continue;
        }
        Picker dialog;
        if(identify(w,&dialog)&&dialog.pid==previous){
            handled=w;
            BOOL hidden=FALSE,connected=askMac(&dialog,&hidden);
            if(hidden){
                // If the app needs additional input or rejected the path,
                // keep its own controls available. Also recover on EOF.
                for(int i=0;connected&&i<8&&IsWindow(w);i++)Sleep(20);
                if(ownerPid(w)==dialog.pid&&!IsWindowVisible(w))ShowWindowAsync(w,SW_SHOWNORMAL);
            }
            if(!connected)return 0;
        }
    }
}

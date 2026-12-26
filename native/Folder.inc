// Only handle a filesystem view of Wine's Explorer opened by this launch.
// The desktop and Explorer windows belonging to other apps stay untouched.
static BOOL foldersOnly;
static BOOL wineExplorer(DWORD pid){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return FALSE;
    WCHAR image[1024],base[MAX_PATH];DWORD count=1024;
    BOOL found=QueryFullProcessImageNameW(process,0,image,&count);
    CloseHandle(process);
    UINT n=GetWindowsDirectoryW(base,MAX_PATH);
    if(!found||!n||n>=MAX_PATH||_wcsnicmp(image,base,n))return FALSE;
    const WCHAR *relative=image+n;
    return !_wcsicmp(relative,L"\\explorer.exe")||
           !_wcsicmp(relative,L"\\system32\\explorer.exe")||
           !_wcsicmp(relative,L"\\syswow64\\explorer.exe");
}
static BOOL folderAddress(HWND window,DWORD pid,WCHAR path[1024]){
    if(ownerPid(window)!=pid||!isClass(window,L"ExplorerWClass"))return FALSE;
    HWND bar=FindWindowExW(window,NULL,L"ReBarWindow32",NULL);
    HWND box=bar?FindWindowExW(bar,NULL,L"ComboBoxEx32",NULL):NULL;
    HWND combo=box?FindWindowExW(box,NULL,L"ComboBox",NULL):NULL;
    HWND edit=combo?FindWindowExW(combo,NULL,L"Edit",NULL):NULL;
    if(!edit||ownerPid(edit)!=pid||!IsWindowVisible(edit))return FALSE;
    // The caption is only a basename. Wine expands the address when
    // entering edit mode (CBEN_BEGINEDIT), without typing or navigation.
    DWORD_PTR unused;
    if(!SendMessageTimeoutW(edit,WM_SETFOCUS,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,300,&unused)||
       !message(edit,WM_GETTEXT,1024,(LPARAM)path))return FALSE;
    WCHAR drive=path[0];
    if(!((drive>=L'A'&&drive<=L'Z')||(drive>=L'a'&&drive<=L'z'))||
        path[1]!=L':'||path[2]!=L'\\'||wcslen(path)>=1023||
        wcspbrk(path+2,L"\r\n\t/:*?\"<>|"))return FALSE;
    DWORD flags=GetFileAttributesW(path);
    return flags!=INVALID_FILE_ATTRIBUTES&&(flags&FILE_ATTRIBUTE_DIRECTORY);
}
static BOOL forwardFolder(HWND window,DWORD pid){
    if(!wineExplorer(pid))return TRUE;
    WCHAR path[1024]={0},check[1024]={0};
    if(!folderAddress(window,pid,path))return TRUE;
    char frame[4096]="VLP1:R";
    int length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,(int)wcslen(path),
                                   frame+6,sizeof(frame)-7,NULL,NULL);
    if(length<=0)return TRUE;
    frame[length+6]='\n';DWORD n=0;
    if(!WriteFile(toMac,frame,length+7,&n,NULL)||n!=(DWORD)(length+7))return FALSE;
    char reply[2];DWORD used=0;
    while(used<2){
        if(!ReadFile(fromMac,reply+used,2-used,&n,NULL)||!n)return FALSE;
        used+=n;
    }
    // No acknowledgement means the original folder view remains usable.
    if(reply[0]=='Y'&&reply[1]=='\n'&&IsWindowEnabled(window)&&
       folderAddress(window,pid,check)&&!wcscmp(path,check))
        PostMessageW(window,WM_CLOSE,0,0);
    return TRUE;
}

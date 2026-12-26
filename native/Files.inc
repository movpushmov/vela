static NSData *librarySnapshot;
static Str libraryPath(void){return join(appdir(),@"Library-v2.json");}
static Str readPath(void){return has(libraryPath())?libraryPath():join(appdir(),@"Library.json");}
static BOOL saveLibrary(Str s){
    NSData *d=bytes(s);Dict obj=decodeData(d);
    if(![obj isKindOfClass:NSDictionary.class]||![obj[@"games"] isKindOfClass:NSArray.class]||![obj[@"bottles"] count]||d.length>16000000)return NO;
    if(!mkdirp(appdir()))return NO;
    int fd=open([join(appdir(),@".write.lock")fileSystemRepresentation],O_CREAT|O_NOFOLLOW|O_RDWR|O_CLOEXEC,0600);
    if(fd<0)return NO;
    BOOL done=NO;
    if(!flock(fd,LOCK_EX|LOCK_NB)){
        NSData *onDisk=limited(readPath(),16000000);
        if((!librarySnapshot&&!has(readPath()))||[librarySnapshot isEqual:onDisk]){
            done=[d writeToFile:libraryPath() options:NSDataWritingAtomic error:nil];
            if(done)librarySnapshot=d;
        }
    }
    close(fd);return done;
}
static BOOL containsData(NSData *d,Str literal){
    return [d rangeOfData:bytes(literal) options:0 range:NSMakeRange(0,d.length)].location!=NSNotFound;
}
static Dict inspect(Str p){
    if(![p.pathExtension.lowercaseString isEqual:@"exe"]||dir(p))return @{};
    NSFileHandle *f=[NSFileHandle fileHandleForReadingAtPath:p];
    NSData *d=[f readDataUpToLength:8388608 error:nil];[f closeFile];
    const uint8_t *v=d.bytes;
    if(d.length<64||v[0]!='M'||v[1]!='Z')return @{};
    uint32_t pe=0;memcpy(&pe,v+60,4);
    if(pe<64||pe>d.length-26||memcmp(v+pe,"PE\0\0",4))return @{};
    int machine=v[pe+4]+v[pe+5]*256;
    if(machine!=0x8664&&machine!=0x14c)return @{};
    Str parent=p.stringByDeletingLastPathComponent,name=p.lastPathComponent.lowercaseString;
    Str gameData=[p.stringByDeletingPathExtension stringByAppendingString:@"_Data"];
    BOOL unity=dir(gameData)&&(has(join(parent,@"UnityPlayer.dll"))||has(join(gameData,@"globalgamemanagers"))||has(join(gameData,@"mainData")));
    int api=unity?11:0;
    for(int i=12;!api&&i>=8;i--){Str key=[NSString stringWithFormat:@"d3d%d.dll",i];if(containsData(d,key)||containsData(d,key.uppercaseString))api=i;}
    BOOL setup=[@[@"setup",@"setup32",@"setup64",@"setup_x86",@"setup_x64",@"install",@"installer",@"installer32",@"installer64"]containsObject:name.stringByDeletingPathExtension];
    Str format=@"exe";
    for(Str marker in @[@"Inno Setup",@"Nullsoft.NSIS",@"NullsoftInst",@"Nullsoft Install System",@"InstallShield"]){
        if(containsData(d,marker)||[d rangeOfData:[marker dataUsingEncoding:NSUTF16LittleEndianStringEncoding] options:0 range:NSMakeRange(0,d.length)].location!=NSNotFound){
            setup=YES;format=[marker hasPrefix:@"Inno"]?@"inno":[marker hasPrefix:@"Nullsoft"]?@"nsis":@"shield";break;
        }
    }
    return @{@"bits":@(machine==0x14c?32:64),@"api":@(api),@"dll":@((v[pe+23]&0x20)!=0),@"unity":@(unity),@"valid":@YES,@"installer":@(setup),@"format":format};
}
static void pickFile(Str kind,Str start){
    NSOpenPanel *p=NSOpenPanel.openPanel;
    BOOL folder=[kind isEqual:@"installLive"]||[kind isEqual:@"addBottle"]||[kind isEqual:@"installFolder"];p.canChooseDirectories=folder;p.canChooseFiles=!folder;
    if(start.isAbsolutePath){
        while(start.length>1&&!dir(start))start=start.stringByDeletingLastPathComponent;
        if(dir(start))p.directoryURL=url(start);
    }
    if([kind isEqual:@"installFolder"]){p.canCreateDirectories=YES;p.message=L(@"folder.gameHint");p.prompt=L(@"folder.select");}
    if([kind isEqual:@"installLive"]){p.canCreateDirectories=YES;p.message=L(@"installer.paste");p.prompt=L(@"installer.copyPath");}
    if([kind isEqual:@"installedExe"])p.message=L(@"installer.chooseMain");
    BOOL companions=[kind isEqual:@"companionPicker"];
    if(companions){p.message=L(@"companion.choose");p.prompt=L(@"common.add");}
    p.allowsMultipleSelection=companions||[kind isEqual:@"choose"];
    if(!folder)p.allowedContentTypes=[kind isEqual:@"artFile"]?@[UTTypeImage]:[kind isEqual:@"installer"]?@[exeType(),[UTType typeWithFilenameExtension:@"msi"]]:@[exeType()];
    [p beginSheetModalForWindow:window completionHandler:^(NSModalResponse answer){
        if(answer==NSModalResponseOK){
            NSMutableArray *paths=[NSMutableArray array];for(NSURL *u in p.URLs)[paths addObject:u.URLByStandardizingPath.path];
            emit(@{@"kind":@"chosen",@"v":kind,@"owner":companions?start:@"",@"paths":paths});
        }
    }];
}
static BOOL regular(Str p){struct stat s;return !lstat(p.fileSystemRepresentation,&s)&&S_ISREG(s.st_mode);}
static Str fingerprint(Str p){struct stat s;if(lstat(p.fileSystemRepresentation,&s)||!S_ISREG(s.st_mode)||s.st_size>8388608)return @"";
    return [NSString stringWithFormat:@"%llu.%@",s.st_ino,sha(limited(p,8388608))];}
// Generated from the verified upstream artifacts and the local D3D11 build.
#include "VelaDigests.h"
static Str const fixedHash = VELA_PATCHED_SHA256;
static Str const stockHash = VELA_STOCK_SHA256;
static Str const coreHash = VELA_CORE_SHA256;
static BOOL renameSafe(Str a,Str b,BOOL swap){return !renamex_np(a.fileSystemRepresentation,b.fileSystemRepresentation,swap?RENAME_SWAP:RENAME_EXCL);}
static BOOL restoreLocal(Str folder,Str journal){
    if(!has(journal))return YES;
    NSArray *changes=decodeData(limited(journal,16384));
    if(![changes isKindOfClass:NSArray.class])return NO;
    for(Dict c in changes.reverseObjectEnumerator){
        if(![@[@"d3d11.dll",@"d3d10core.dll"]containsObject:string(c[@"name"]).lowercaseString]||!safeToken(c[@"token"]))return NO;
        Str t=join(folder,c[@"name"]),tmp=join(folder,[@".vela-" stringByAppendingString:c[@"token"]]);
        Str saved=string(c[@"old"]),expected=string(c[@"new"]);
        if(!expected.length)return NO;
        if(saved.length && [fingerprint(tmp)isEqual:saved]){
            if(!renameSafe(tmp,t,[fingerprint(t)isEqual:expected]))return NO;
        }else if(!saved.length&&[fingerprint(t)isEqual:expected]){
            if(!renameSafe(t,tmp,NO))return NO;
        }else if(saved.length&&![fingerprint(t)isEqual:saved])return NO;
        if(has(tmp)&&(![fingerprint(tmp)isEqual:expected]||unlink(tmp.fileSystemRepresentation)))return NO;
    }
    return !unlink(journal.fileSystemRepresentation);
}
static Str stageLocal(Str folder,Str journal,BOOL patch){
    Str lower=folder.lastPathComponent.lowercaseString;
    if([@[@"system32",@"syswow64",@"winsxs",@"steam"]containsObject:lower]||[folder.lowercaseString containsString:@"/launcher/portal/binaries/"])return L(@"folder.invalid");
    NSMutableArray *changes=[NSMutableArray array];
    for(Str key in @[@"d3d11.dll",@"d3d10core.dll"]){
        BOOL main=[key isEqual:@"d3d11.dll"];Str hash=main?(patch?fixedHash:stockHash):coreHash;
        Str name=key;int matches=0;
        for(Str n in [FM() contentsOfDirectoryAtPath:folder error:nil])if([n.lowercaseString isEqual:key]){name=n;matches++;}
        Str target=join(folder,name),token=uuid(),tmp=join(folder,[@".vela-" stringByAppendingString:token]);
        Str old=fingerprint(target);
        if([old hasSuffix:hash])continue;
        if(matches && (matches!=1||!main||![old hasSuffix:stockHash])){
            if(!patch)continue;
            return [NSString stringWithFormat:L(@"dxvk.conflict"),name];
        }
        Str asset=main?(patch?@"VelaDXVK64.dll":@"OriginalDXVK64.dll"):key;
        NSData *d=limited(join(res(),asset),8388608);
        if(![sha(d)isEqual:hash])return L(@"dxvk.corrupt");
        if(![d writeToFile:tmp options:NSDataWritingWithoutOverwriting error:nil])return L(@"dxvk.noAccess");
        Str staged=fingerprint(tmp);if(![staged hasSuffix:hash])return L(@"dxvk.verify");
        [changes addObject:@{@"name":name,@"old":old,@"new":staged,@"token":token}];
        if(![bytes(encode(changes))writeToFile:journal options:NSDataWritingAtomic error:nil]){
            if([fingerprint(tmp)isEqual:staged])unlink(tmp.fileSystemRepresentation);return L(@"dxvk.log");
        }
        if(!renameSafe(tmp,target,old.length>0))return L(@"dxvk.attach");
        if(old.length&&![fingerprint(tmp)isEqual:old]){renameSafe(tmp,target,YES);return L(@"dxvk.changed");}
    }
    return @"";
}
static int acquire(Dict task,Str *error,Str *journal){
    Str folder=string(task[@"cwd"]).stringByResolvingSymlinksInPath;struct stat s;
    if(stat(folder.fileSystemRepresentation,&s)){*error=L(@"error.folderMissing");return -1;}
    Str path=join(appdir(),@"DXVK2");mkdirp(path);
    Str base=join(path,[NSString stringWithFormat:@"%d-%llu",s.st_dev,s.st_ino]);
    *journal=[base stringByAppendingString:@".json"];
    int fd=open([[base stringByAppendingString:@".lock"]fileSystemRepresentation],O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
    BOOL use=[task[@"dxvk"]boolValue],patched=[task[@"patched"]boolValue];
    if(fd<0){*error=L(@"error.launchLock");return -1;}
    if(!flock(fd,LOCK_EX|LOCK_NB)){
        if(!restoreLocal(folder,*journal))*error=L(@"dxvk.restore");
        else if(use){*error=stageLocal(folder,*journal,patched);if((*error).length)restoreLocal(folder,*journal);}
        if(!(*error).length){char mode=use?(patched?'P':'D'):'N';if(pwrite(fd,&mode,1,0)!=1||flock(fd,LOCK_SH))*error=L(@"error.folderLock");}
    }else{
        char mode=0;
        if(flock(fd,LOCK_SH)||pread(fd,&mode,1,0)!=1||mode!=(use?(patched?'P':'D'):'N'))*error=L(@"dxvk.busy");
    }
    if((*error).length){close(fd);return -1;}return fd;
}
static BOOL releaseFolder(int fd,Str path,Str journal){
    if(fd<0)return YES;
    flock(fd,LOCK_UN);BOOL ok=flock(fd,LOCK_EX|LOCK_NB)||restoreLocal(path.stringByResolvingSymlinksInPath,journal);
    close(fd);return ok;
}

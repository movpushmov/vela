// Mach9 can update an Intel Wine prefix. Do so only on a private APFS
// clone, after user approval. Keep the original directory as the backup.
#import <sys/clonefile.h>
#import <fcntl.h>
#import <stdio.h>

typedef NS_ENUM(int, PrefixKind){ PrefixNew, PrefixNative, PrefixIntel, PrefixInvalid };

static uint16_t peMachine(Str path){
    NSData *image=limited(path,64*1024*1024);
    if(image.length<64)return 0;
    const uint8_t *p=image.bytes;
    if(p[0]!='M'||p[1]!='Z')return 0;
    uint32_t off=0;
    memcpy(&off,p+0x3c,4);
    if(off>image.length-6||memcmp(p+off,"PE\0\0",4))return 0;
    uint16_t type=0;
    memcpy(&type,p+off+4,2);
    return type;
}
static PrefixKind prefixKind(Str path){
    if(!path.isAbsolutePath||[path isEqual:@"/"])return PrefixInvalid;
    Str reg=join(path,@"system.reg"),dll=join(path,@"drive_c/windows/system32/ntdll.dll");
    if(!has(reg))return has(dll)||has(join(path,@"user.reg"))?PrefixInvalid:PrefixNew;
    switch(peMachine(dll)){
        case 0xaa64: case 0xa641: case 0xa64e:return PrefixNative;
        case 0x8664:return PrefixIntel;
        default:return PrefixInvalid;
    }
}
static BOOL internalDrive(Str root){
    Str c=join(root,@"drive_c");
    if(![join(root,@"dosdevices/c:").stringByResolvingSymlinksInPath isEqual:c])return NO;
    for(Str component in @[@"system.reg",@"user.reg",@"drive_c/windows/system32/ntdll.dll",@"dosdevices"]){
        Str path=join(root,component);
        if(!has(path)||![path.stringByResolvingSymlinksInPath isEqual:path])return NO;
    }
    return regular(join(root,@"system.reg"))&&regular(join(root,@"user.reg"));
}
static NSArray *prefixStamp(Str root){
    NSMutableArray *stamp=NSMutableArray.array;
    for(Str item in @[@"",@"system.reg",@"user.reg",@"drive_c/windows/system32/ntdll.dll"]){
        Str path=item.length?join(root,item):root;
        struct stat s;
        if(lstat(path.fileSystemRepresentation,&s)||S_ISLNK(s.st_mode))return nil;
        [stamp addObject:@[@(s.st_dev),@(s.st_ino),@(s.st_size),@(s.st_mtimespec.tv_sec),@(s.st_mtimespec.tv_nsec)]];
    }
    return stamp;
}
// Fingerprint the directory separately. Wine legitimately replaces registry files
// during an upgrade. An interrupted upgrade may even leave a file missing.
static BOOL sameUpgradeFolder(Str folder,NSArray *stamp){
    struct stat s;
    return stamp.count>=2 && !lstat(folder.fileSystemRepresentation,&s) && S_ISDIR(s.st_mode)
        && [stamp[0] isEqual:@(s.st_dev)] && [stamp[1] isEqual:@(s.st_ino)];
}
static Dict upgradePlan(Str root){
    if(prefixKind(root)!=PrefixIntel||!internalDrive(root)||[root isEqual:home()])return nil;
    NSArray *stamp=prefixStamp(root);
    if(!stamp)return nil;
    NSDateFormatter *date=NSDateFormatter.new;
    date.locale=[NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    date.dateFormat=@"yyyy-MM-dd HHmmss";
    Str name=[NSString stringWithFormat:@"Vela Backup %@ %@",[date stringFromDate:NSDate.date],[uuid() substringToIndex:8]];
    return @{@"source":root,@"backup":join(root.stringByDeletingLastPathComponent,name),@"stamp":stamp};
}
static Str confirmUpgrade(Str path,Dict *approved){
    Str root=path.stringByResolvingSymlinksInPath;
    PrefixKind kind=prefixKind(root);
    if(kind==PrefixInvalid)return L(@"upgrade.invalid");
    for(Run *other in jobs.allValues){
        if((kind==PrefixIntel||other.upgrade)&&
           [string(other.spec[@"prefix"]).stringByResolvingSymlinksInPath isEqual:root])return L(@"upgrade.busy");
    }
    if(kind!=PrefixIntel)return @"";
    Dict plan=upgradePlan(root);
    if(!plan)return L(@"upgrade.invalid");
#ifdef VELA_TEST
    // A test build must never authorize a real environment from an alert.
    return L(@"upgrade.cancel");
#else
    NSAlert *alert=NSAlert.new;
    alert.messageText=L(@"upgrade.title");
    alert.informativeText=[NSString stringWithFormat:@"%@\n\n%@\n%@\n\n%@\n%@",
        L(@"upgrade.explain"),L(@"upgrade.location"),root,L(@"upgrade.backup"),plan[@"backup"]];
    [alert addButtonWithTitle:L(@"upgrade.accept")];
    [alert addButtonWithTitle:L(@"common.cancel")].keyEquivalent=@"\e";
    if([alert runModal]!=NSAlertFirstButtonReturn)return L(@"upgrade.cancel");
    *approved=plan;
    return @"";
#endif
}
static BOOL waitForUpgradeTask(NSTask *task,int seconds){
    dispatch_semaphore_t done=dispatch_semaphore_create(0);
    task.terminationHandler=^(NSTask *finished){dispatch_semaphore_signal(done);};
    if(![task launchAndReturnError:nil])return NO;
    if(dispatch_semaphore_wait(done,dispatch_time(DISPATCH_TIME_NOW,(int64_t)seconds*NSEC_PER_SEC))){
        // This is our waiter or updater, never a server or a user's program.
        if(task.running)[task terminate];
        return NO;
    }
    return task.terminationStatus==0;
}
static BOOL prefixIdle(Str root,int timeout){
    // -w waits for a server to exit. Never terminate an existing session.
    Str server=join(res(),@"wine/bin/wineserver");
    return waitForUpgradeTask(process(server,@[@"-w"],root,@{@"WINEPREFIX":root,@"WINEDEBUG":@"-all"}),timeout);
}
static BOOL updateClone(Str path){
    Dict env=@{@"WINEPREFIX":path,@"WINEDEBUG":@"-all",
        @"WINEDLLOVERRIDES":@"winemenubuilder.exe,mscoree,mshtml,winemac.drv=d"};
    NSTask *task=process(join(res(),@"wine/bin/wine"),@[@"wineboot",@"-u"],path,env);
    return waitForUpgradeTask(task,90);
}
static Str performUpgrade(Dict plan,BOOL (^update)(Str)){
    Str root=plan[@"source"],copy=plan[@"backup"];
    if(!root||!copy||![copy.stringByDeletingLastPathComponent isEqual:root.stringByDeletingLastPathComponent])
        return L(@"upgrade.invalid");
    int fd=open(root.fileSystemRepresentation,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return L(@"upgrade.invalid");
    @try{
        if(flock(fd,LOCK_EX|LOCK_NB)||!prefixIdle(root,2))return L(@"upgrade.busy");
        if(![prefixStamp(root) isEqual:plan[@"stamp"]]||!internalDrive(root)||prefixKind(root)!=PrefixIntel)
            return L(@"upgrade.changed");
        // Never follow the Z: link, overwrite a backup or fall back to copying
        // a potentially very large game library on a volume without cloning.
        if(clonefile(root.fileSystemRepresentation,copy.fileSystemRepresentation,CLONE_NOFOLLOW|CLONE_ACL))
            return L(@"upgrade.clone");
        NSArray *identity=prefixStamp(copy).firstObject;
        BOOL success=NO;
        @try{
            if(!identity||!internalDrive(copy)||prefixKind(copy)!=PrefixIntel)return L(@"upgrade.invalid");
            if(!update(copy)||!prefixIdle(copy,30)||prefixKind(copy)!=PrefixNative||!internalDrive(copy))
                return L(@"upgrade.failed");
            if(!prefixIdle(root,2)||![prefixStamp(root) isEqual:plan[@"stamp"]]||
               !internalDrive(root)||!sameUpgradeFolder(copy,identity))return L(@"upgrade.changed");
            // One filesystem operation puts the upgraded copy at the original
            // path and the untouched original at the advertised backup path.
            if(renamex_np(root.fileSystemRepresentation,copy.fileSystemRepresentation,RENAME_SWAP))
                return L(@"upgrade.failed");
            success=YES;
            return @"";
        }@finally{
            if(!success&&sameUpgradeFolder(copy,identity)&&prefixIdle(copy,2)&&sameUpgradeFolder(copy,identity))
                [FM()removeItemAtPath:copy error:nil];
        }
    }@finally{close(fd);}
}

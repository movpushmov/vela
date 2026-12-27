#import <mach/mach_time.h>
@interface Run:NSObject
@property(copy) Dict spec,upgrade;
@property(copy) NSString *resumeFrameMode;
@property(strong) NSTask *task,*trace,*panelTask;
@property(strong) NSMutableArray *samples,*packets;
@property(strong) NSDate *started,*recording;
@property(copy) NSString *key,*log,*journal;
@property int pid,lockFD;
@property double lastEnd,received,lastTrace;
@property BOOL finished;
@property(strong) NSMutableSet<NSString *> *launchedCompanions;
@property(strong) NSFileHandle *answers;
@property(strong) NSSavePanel *panel;
@property(copy) NSString *lastDirectory;
@property(copy) NSDictionary *chosenFolder;
@end
@implementation Run @end
static NSMutableDictionary<NSString *,Run*> *jobs;
static BOOL hasTasks(void){return jobs.count>0;}
static Str pathFor(Run *job){return join(logs(),job.key);}
static Str reportFolder(Str key){return join(join(logs(),key),@"Reports");}
static Str reports(Str key){Str folder=reportFolder(key);mkdirp(folder);return folder;}
static Run *front;
static void refreshFront(void);
static void stopTrace(Run *s){if(s.trace.running)[s.trace terminate];s.trace=nil;}
static NSMutableDictionary *cleanEnv(Dict env){
    NSMutableDictionary *d=[NSProcessInfo.processInfo.environment mutableCopy];
    for(Str k in d.allKeys)for(Str pre in @[@"WINE",@"DXVK_",@"DXMT_",@"MTL_HUD",@"MVK_CONFIG",@"MTLD3D",@"VELA_TEXTURE_",@"FEX_",@"DYLD_"])if([k hasPrefix:pre])[d removeObjectForKey:k];
    [d addEntriesFromDictionary:env];return d;
}
static NSTask *process(Str executable,NSArray *args,Str folder,Dict env){
    NSTask *p=NSTask.new;p.executableURL=url(executable);p.arguments=args;
    if(folder.length)p.currentDirectoryURL=url(folder);
    p.environment=cleanEnv(env);p.standardInput=NSFileHandle.fileHandleWithNullDevice;p.standardOutput=NSFileHandle.fileHandleWithNullDevice;p.standardError=NSFileHandle.fileHandleWithNullDevice;
    return p;
}
static Dict processes(void){
    NSTask *p=process(@"/bin/ps",@[@"-axww",@"-o",@"pid=,comm="],nil,@{});
    NSPipe *pipe=NSPipe.pipe;p.standardOutput=pipe;
    if(![p launchAndReturnError:nil])return @{};
    Str raw=utf([pipe.fileHandleForReading readDataToEndOfFile]);[p waitUntilExit];NSMutableDictionary *result=[NSMutableDictionary dictionary];
    for(Str line in [raw componentsSeparatedByString:@"\n"]){
        if(![line.lowercaseString hasSuffix:@".exe"])continue;
        NSScanner *sc=[NSScanner scannerWithString:line];int pid=0;if(![sc scanInt:&pid])continue;
        Str path=[[line substringFromIndex:sc.scanLocation]stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
        Str name=[path stringByReplacingOccurrencesOfString:@"\\" withString:@"/"].lastPathComponent.lowercaseString;
        if([path.lowercaseString hasPrefix:@"z:\\"])path=[[path substringFromIndex:2]stringByReplacingOccurrencesOfString:@"\\" withString:@"/"];
        result[name]=@{@"pid":@(pid),@"path":path};
    }return result;
}
static BOOL sharedDir(Str src,Str dst){
    if(!src.length||!dst.length||!has(src))return NO;
    if(has(dst))return [dst.stringByResolvingSymlinksInPath isEqual:src.stringByResolvingSymlinksInPath];
    if(!mkdirp(dst.stringByDeletingLastPathComponent))return NO;
    return [FM()createSymbolicLinkAtPath:dst withDestinationPath:src error:nil];
}
#include "PrefixUpgrade.inc"
// Only invoked from the background launch queue, on the first SteamCMD run.
// Verify the complete archive before asking the system extractor for one member.
static NSData *steamBootstrapAt(Str archive){
    if(![sha(limited(archive,4000000))isEqual:VELA_STEAMCMD_ZIP_SHA256])return nil;
    NSTask *extract=process(@"/usr/bin/unzip",@[@"-p",archive,@"steamcmd.exe"],nil,@{});
    NSPipe *pipe=NSPipe.pipe;extract.standardOutput=pipe;
    if(![extract launchAndReturnError:nil])return nil;
    NSData *exe=pipe.fileHandleForReading.readDataToEndOfFile;
    [extract waitUntilExit];
    return !extract.terminationStatus&&[sha(exe)isEqual:VELA_STEAMCMD_SHA256]?exe:nil;
}
static NSData *downloadSteamBootstrap(void){
    Str temp=join(NSTemporaryDirectory(),uuid());
    if(![FM()createDirectoryAtPath:temp withIntermediateDirectories:NO attributes:@{NSFilePosixPermissions:@0700} error:nil])return nil;
    @try{
        Str archive=join(temp,@"steamcmd.zip");
        NSTask *get=process(@"/usr/bin/curl",@[@"-q",@"--silent",@"--fail",@"--location",@"--proto",@"=https",
            @"--proto-redir",@"=https",@"--connect-timeout",@"15",@"--max-time",@"90",@"--max-filesize",@"4000000",
            @"--output",archive,VELA_STEAMCMD_URL],temp,@{});
        if(![get launchAndReturnError:nil])return nil;
        [get waitUntilExit];
        return get.terminationStatus?nil:steamBootstrapAt(archive);
    }@finally{[FM()removeItemAtPath:temp error:nil];}
}
// Register a private window driver only when requested. Persist a receipt
// before each change so the next ordinary launch can recover after a crash.
// Do not edit user.reg text or take over a third-party driver.
static Str configureGraphics(Dict p,BOOL fresh){
    Dict env=p[@"env"];
    BOOL layer=env[@"VELA_TEXTURE_DIR"]!=nil, focus=env[@"VELA_TEXTURE_FOCUS"]!=nil;
    if(!graphicsPrefix(p))return layer||focus?L(@"texture.environment"):@"";
    Str folder=p[@"prefix"],exe=p[@"wine"],receipt=join(folder,@"Vela-window.marker");
    NSData *tag=bytes(@"vela,mac");
    BOOL pending=has(receipt),restore=!layer && has(join(folder,@"Vela-d3d9.marker"));
    if(!layer && !focus && !pending && !restore)return @"";
    if(!directLayerPath(receipt) || (pending && ![limited(receipt,32) isEqual:tag]) ||
       !prefixIdle(folder,fresh?15:8))return L(@"frame.windowError");
    if(restore && !restoreD3D9(folder))return L(@"texture.custom");
    if(pending && !focus) {
        Str choice=windowDriverPreference(folder);
        if([choice isEqual:@"vela,mac"]){
            NSTask *reg=process(exe,@[@"reg",@"delete",@"HKCU\\Software\\Wine\\Drivers",
                @"/v",@"Graphics",@"/f"],folder,env);
            if(!waitForUpgradeTask(reg,30) || !prefixIdle(folder,15) ||
               ![windowDriverPreference(folder) isEqual:@""])return L(@"frame.windowError");
        }
        // A user-selected driver must remain untouched.
        if(![FM() removeItemAtPath:receipt error:nil])return L(@"frame.windowError");
    }
    if(!layer)return focus?L(@"frame.windowError"):@"";
    Str choice=focus?windowDriverPreference(folder):@"";
    if(!choice)return L(@"frame.windowError");
    Str error=prepareTextureLayer(p);
    if(error.length || !focus)return error;
    if(!installWindowFiles(folder))return L(@"frame.windowError");
    if(!choice.length) {
        if(!pending && ![tag writeToFile:receipt options:NSDataWritingWithoutOverwriting error:nil])
            return L(@"frame.windowError");
        NSTask *reg=process(exe,@[@"reg",@"add",@"HKCU\\Software\\Wine\\Drivers",
            @"/v",@"Graphics",@"/t",@"REG_SZ",@"/d",@"vela,mac",@"/f"],folder,env);
        if(!waitForUpgradeTask(reg,30) || !prefixIdle(folder,15) ||
           ![windowDriverPreference(folder) isEqual:@"vela,mac"])return L(@"frame.windowError");
    }
    return @"";
}
static Str prepare(Dict p){
    Str folder=p[@"prefix"],exe=p[@"wine"];Dict env=p[@"env"];
    if(![FM() isExecutableFileAtPath:exe])return L(@"env.noEngine");
    if(!folder.isAbsolutePath||![folder isEqual:env[@"WINEPREFIX"]])return L(@"env.path");
    PrefixKind kind=prefixKind(folder);
    if(kind==PrefixInvalid||kind==PrefixIntel)return L(@"upgrade.invalid");
    if(kind==PrefixNew){
        if(![folder hasPrefix:join(appdir(),@"Bottles/")]||!mkdirp(folder))return L(@"env.missing");
        NSMutableDictionary *boot=[@{@"WINEPREFIX":folder,@"WINEDEBUG":@"-all",@"WINEDLLOVERRIDES":@"winemenubuilder.exe=d;mscoree,mshtml=d"}mutableCopy];
        for(Str name in @[@"WINENCPU",@"WINEMSYNC",@"FEX_X87REDUCEDPRECISION",@"FEX_STRICTINPROCESSSPLITLOCKS"])if(env[name])boot[name]=env[name];
        NSTask *setup=process(exe,@[@"wineboot",@"-i"],folder,boot);NSError *err=nil;
        if(![setup launchAndReturnError:&err])return errorText(err);
        [setup waitUntilExit];if(setup.terminationStatus)return L(@"env.prepare");
        for(int i=0;i<200&&!has(join(folder,@"system.reg"));i++)usleep(150000);
        if(!has(join(folder,@"system.reg")))return L(@"env.registry");
    }
    Str graphics=configureGraphics(p,kind==PrefixNew);
    if (graphics.length) return graphics;
    if(p[@"windows"]||p[@"sharedFolders"]){
        Str name=string(p[@"exe"]).lastPathComponent,profile=string(p[@"profilePrefix"]);
        if(!safeToken(profile)||!profileComponent(name)||[p[@"client"]length]||
           ![folder isEqual:join(join(appdir(),@"Bottles"),profile)]||
           !directLayerPath(folder))return L(@"env.profile");
        if(p[@"windows"]){
            Str key=[@"HKCU\\Software\\Wine\\AppDefaults\\" stringByAppendingString:name];
            NSTask *reg=process(exe,@[@"reg",@"add",key,@"/v",@"Version",@"/t",@"REG_SZ",@"/d",p[@"windows"],@"/f"],folder,env);
            if(![reg launchAndReturnError:nil])return L(@"env.readRegistry");
            [reg waitUntilExit];
            if(reg.terminationStatus)return L(@"env.version");
        }
        for(Str rel in p[@"sharedFolders"]){
            if(!userDataPath(rel))return L(@"env.sharedPath");
            Str src=userFolder(join(appdir(),@"Bottles/Metal"),rel),dest=userFolder(folder,rel);
            Str parent=dest.stringByDeletingLastPathComponent;
            if(![src isEqual:src.stringByResolvingSymlinksInPath]||![parent isEqual:parent.stringByResolvingSymlinksInPath]||
               !mkdirp(src)||!sharedDir(src,dest))return L(@"env.sharedFolder");
        }
    }
    if(p[@"steamSource"]){
        Str to=[p[@"args"]firstObject];Str source=p[@"steamSource"];
        if(!has(source)||!sharedDir(source.stringByDeletingLastPathComponent,to.stringByDeletingLastPathComponent))return L(@"env.steam");
    }
    if(p[@"cmd"]){
        Str dir=join(folder,@"drive_c/SteamCMD");Str file=join(dir,@"steamcmd.exe");
        if(!has(file)){
            NSData *d=downloadSteamBootstrap();
            if(!mkdirp(dir)||![sha(d)isEqual:VELA_STEAMCMD_SHA256]||![d writeToFile:file options:NSDataWritingWithoutOverwriting error:nil])return L(@"cmd.prepare");
        }
    }
    return @"";
}
static Str publishCMD(Dict p){
    Str aid=p[@"cmdID"],dest=p[@"steamRoot"];if(!positive(aid,YES)||!has(join(dest,@"steam.exe")))return L(@"cmd.select");
    Str base=join(p[@"prefix"],@"drive_c/SteamCMD/steamapps"),name=[NSString stringWithFormat:@"appmanifest_%@.acf",aid];
    Str manifest=join(base,name);Dict f=fields(manifest);Str sub=string(f[@"installdir"]);
    if(![f[@"appid"]isEqual:aid]||[f[@"stateflags"]intValue]!=4||![sub isEqual:sub.lastPathComponent]||[sub containsString:@"\\"])return L(@"cmd.install");
    Str from=child(join(base,@"common"),sub),to=child(join(dest,@"steamapps/common"),sub),record=join(join(dest,@"steamapps"),name);
    if(!dir(from)||!to||has(to)||has(record)||!mkdirp(to.stringByDeletingLastPathComponent)||!renameSafe(from,to,NO))return L(@"cmd.conflict");
    if(![limited(manifest,4194304)writeToFile:record options:NSDataWritingWithoutOverwriting error:nil]){renameSafe(to,from,NO);return L(@"cmd.manifest");}
    renameSafe(manifest,[manifest stringByAppendingString:@".done"],NO);return @"";
}
#include "Companions.inc"
#include "Panels.inc"
#include "Telemetry.inc"
static void sessionList(void){
    NSMutableDictionary *ids=[NSMutableDictionary dictionary];for(Str key in jobs)ids[key]=@(jobs[key].pid);
    emit(@{@"kind":@"sessions",@"data":ids});
}
static void finish(Run *s,Str problem,NSArray *files){
    if(s.finished)return;s.finished=YES;closePanels(s);
    if(s.recording)saveReport(s,YES);
    stopTrace(s);
    if(!releaseFolder(s.lockFD,s.spec[@"cwd"],s.journal))problem=L(@"dxvk.recovery");
    [jobs removeObjectForKey:s.key];refreshFront();sessionList();
    BOOL success=!problem.length;
    BOOL configured=success&&[s.spec[@"configuredDisplay"]boolValue];
    Str storeEngine=@"";
    if(success&&s.pid>1&&[s.spec[@"client"]isEqual:@"Steam"])
        storeEngine=[s.spec[@"route"]isEqual:@"compatibility"]?@"Wine Staging":@"Mach9 • Metal";
    emit(@{@"kind":@"ended",@"v":s.key,@"type":s.spec[@"kind"],@"message":problem?:@"",
        @"paths":files?:@[],@"browsed":string(s.chosenFolder[@"browsed"]),@"data":chartReading(s),
        @"exe":string(s.spec[@"exe"]),@"configuredDisplay":configured?@YES:@NO,@"storeEngine":storeEngine});
#ifdef VELA_TEXTURE_LAB
    if (previewRequested() && success && !hasTasks())
        dispatch_async(dispatch_get_main_queue(),^{ if (!hasTasks()) [NSApp terminate:nil]; });
#endif
}
static void drain(Run *s,NSPipe *pipe){
    [NSData.data writeToFile:s.log atomically:YES];
    NSFileHandle *log=[NSFileHandle fileHandleForWritingAtPath:s.log];NSUInteger left=1048576;
    NSMutableData *pending=[NSMutableData data];
    while(YES){@autoreleasepool{
        NSData *d=pipe.fileHandleForReading.availableData;if(!d.length)break;
        if(left){NSUInteger n=MIN(d.length,left);[log writeData:[d subdataWithRange:NSMakeRange(0,n)] error:nil];left-=n;}
        if(s.spec[@"cmdID"]){Str line=utf(d);NSRange r=[line rangeOfString:@"progress:" options:NSBackwardsSearch];if(r.length){
            int progress=[[line substringFromIndex:NSMaxRange(r)]intValue];if(progress>=0&&progress<=100)notice([NSString stringWithFormat:@"SteamCMD · %d %%",progress]);}}
        if(s.spec[@"exe"]&&[s.spec[@"measure"]boolValue]){
            [pending appendData:d];
            NSRange lf=[pending rangeOfData:bytes(@"\n") options:NSDataSearchBackwards range:NSMakeRange(0,pending.length)];
            if(lf.length){
                NSRange part=NSMakeRange(0,NSMaxRange(lf));
                captureFrames(s,[pending subdataWithRange:part]);
                [pending replaceBytesInRange:part withBytes:NULL length:0];
            }
            if(pending.length>65536)[pending setLength:0];
        }
    }}
    [log closeFile];
}
static void execute(Run *s){
    Dict p=s.spec;Str type=p[@"kind"],folder=p[@"cwd"],prefix=p[@"prefix"],client=string(p[@"client"]);
    BOOL game=[type isEqual:@"game"],install=[type isEqual:@"installer"];
    Str name=string(p[@"exe"]).lastPathComponent.lowercaseString;
    void(^fail)(Str)=^(Str reason){dispatch_async(dispatch_get_main_queue(),^{finish(s,reason,nil);});};
    Dict ps=processes();
    if(game&&name.length&&ps[name]){fail(L(@"launch.open"));return;}
    if(client.length){
        Str path=ps[[client isEqual:@"Steam"]?@"steam.exe":@"epicgameslauncher.exe"][@"path"];
        if(path.length&&![path.lowercaseString isEqual:string([p[@"args"]firstObject]).lowercaseString]){
            fail(L(@"launch.conflict"));return;
        }
    }
    if(s.upgrade){
        Dict plan=s.upgrade;
        if(![prefix.stringByResolvingSymlinksInPath isEqual:plan[@"source"]]){fail(L(@"upgrade.changed"));return;}
        Str result=performUpgrade(plan,^BOOL(Str copy){return updateClone(copy);});
        if(result.length){fail(result);return;}
        dispatch_async(dispatch_get_main_queue(),^{
            s.upgrade=nil;
            [NSUserDefaults.standardUserDefaults setObject:plan[@"backup"] forKey:@"VelaLastBackup"];
            notice(L(@"upgrade.done"));
        });
    }
    Str problem=prepare(p);if(problem.length){fail(problem);return;}
    Dict before=nil;
    if(install){
        problem=prepareInstallation(p);if(problem.length){fail(problem);return;}
        before=installationSnapshot(p);
        dispatch_async(dispatch_get_main_queue(),^{recentSpec=p;recentBefore=before;emit(@{@"kind":@"setupReady",@"v":p[@"installID"]});});
    }
    if(game){
        Str journal=nil;s.lockFD=acquire(p,&problem,&journal);s.journal=journal;
        if(s.lockFD<0){fail(problem);return;}
    }
    NSArray *wrapped=install?panelArgs(p):nil;
    s.task=process(p[@"wine"],wrapped?:p[@"args"],folder,p[@"env"]);
    NSPipe *pipe=NSPipe.pipe;s.task.standardOutput=pipe;s.task.standardError=pipe;
    NSPipe *requests=nil;
    if(wrapped){
        NSPipe *responses=NSPipe.pipe;requests=NSPipe.pipe;
        s.task.standardInput=responses;s.task.standardOutput=requests;
        s.answers=responses.fileHandleForWriting;
        fcntl(s.answers.fileDescriptor,F_SETNOSIGPIPE,1);
    }
    NSError *err=nil;if(![s.task launchAndReturnError:&err]){fail(errorText(err));return;}
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{@autoreleasepool{drain(s,pipe);}});
    if(wrapped)watchPanelPipe(s,s.task,requests,s.answers);
    if(client.length)dispatch_async(dispatch_get_main_queue(),^{connectStoreViewer(p);});
    if(game&&name.length&&(client.length||[p[@"watchChild"]boolValue])){
        int missed=0;BOOL seen=NO;int previous=0;
        for(;;){@autoreleasepool{
            usleep(700000);int pid=[processes()[name][@"pid"]intValue];
            if(pid>1){
                missed=0;seen=YES;
                if(pid!=previous){previous=pid;dispatch_async(dispatch_get_main_queue(),^{attach(s,pid);});}
            }else if(++missed>=(seen?4:180))break;
        }}
        fail(seen?@"":L(@"launch.timeout"));return;
    }
    if(game&&!client.length){
        int pid=s.task.processIdentifier;
        if(pid>1)dispatch_async(dispatch_get_main_queue(),^{if(!s.finished)attach(s,pid);});
    }
    if(([type isEqual:@"store"]||[type isEqual:@"lobby"]||(game&&client.length&&!name.length))){
        usleep(900000);if(s.task.running){fail(@"");return;}
    }
    [s.task waitUntilExit];
    int status=s.task.terminationStatus;
    problem=status?[NSString stringWithFormat:L(@"launch.exit"),status]:@"";
    if(!status&&p[@"cmdID"])problem=publishCMD(p);
    Dict finalSpec=p;
    Dict chosen=s.chosenFolder;
    if(install&&chosen){
        NSMutableDictionary *updated=[p mutableCopy];[updated addEntriesFromDictionary:chosen];finalSpec=updated;
    }
    NSArray *newFiles=install?installedFiles(finalSpec,before):@[];
    dispatch_async(dispatch_get_main_queue(),^{
        if(install)recentSpec=finalSpec;
        finish(s,problem,newFiles);
    });
}
static Str launch(Dict spec){
    Str key=spec[@"id"];
    if(!safeToken(key)||![spec[@"args"]count])return L(@"launch.parameters");
#ifdef VELA_TEXTURE_LAB
    if (previewRequested() && (![spec[@"env"][@"VELA_TEXTURE_FOCUS"] isEqual:@"preview"] ||
        !spec[@"env"][@"VELA_TEXTURE_DIR"] || [spec[@"companions"] count] || [spec[@"extras"] length]))
        return L(@"frame.windowError");
#endif
    if(!jobs)jobs=[NSMutableDictionary dictionary];if(jobs[key])return L(@"launch.pending");
    for(Run *another in jobs.allValues)
        if([another.spec[@"prefix"] isEqual:spec[@"prefix"]] && (graphicsPrefix(spec) || graphicsPrefix(another.spec)))
            return L(@"launch.pending");
    if(![spec[@"wine"]isEqual:join(res(),@"wine/bin/wine")]||![string(spec[@"prefix"])isAbsolutePath]||
       ![spec[@"prefix"] isEqual:spec[@"env"][@"WINEPREFIX"]])return L(@"launch.parameters");
    Dict upgrade=nil;
    Str issue=confirmUpgrade(spec[@"prefix"],&upgrade);
    if(issue.length)return issue;
    if(jobs[key])return L(@"launch.pending");
    Run *s=[Run new];s.key=key;s.spec=spec;s.upgrade=upgrade;s.lockFD= -1;s.samples=NSMutableArray.array;s.packets=NSMutableArray.array;s.started=NSDate.date;
    if(!mkdirp(pathFor(s)))return L(@"launch.logFolder");
    if(upgrade)notice(L(@"upgrade.running"));
    s.log=join(pathFor(s),@"Wine.log");jobs[key]=s;sessionList();refreshFront();
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{@try{execute(s);}@catch(NSException *ex){dispatch_async(dispatch_get_main_queue(),^{finish(s,L(@"launch.process"),nil);});}}});
    return @"";
}

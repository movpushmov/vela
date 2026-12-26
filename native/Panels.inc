// Only the bundled launcher uses this pair of pipes. The program being
// launched sees NUL on stdin and the normal capped Wine log on stdout.
static Str panelPath(Str path,Str prefix){
    if(!path.isAbsolutePath||!prefix.isAbsolutePath||[path rangeOfCharacterFromSet:
       [NSCharacterSet characterSetWithCharactersInString:@"\\:*?\"<>|\n\r\t"]].length)return nil;
    for(Str part in path.pathComponents)if([part hasSuffix:@"."]||[part hasSuffix:@" "])return nil;
    Str drive=join(prefix,@"drive_c"),text;
    if(([path isEqual:drive]||[path hasPrefix:[drive stringByAppendingString:@"/"]])&&
        [join(prefix,@"dosdevices/c:").stringByResolvingSymlinksInPath isEqual:drive.stringByResolvingSymlinksInPath]){
        text=[@"C:" stringByAppendingString:path.length==drive.length?@"/":[path substringFromIndex:drive.length]];
    }else{
        if(![join(prefix,@"dosdevices/z:").stringByResolvingSymlinksInPath isEqual:@"/"])return nil;
        text=[@"Z:" stringByAppendingString:path];
    }
    return [text stringByReplacingOccurrencesOfString:@"/" withString:@"\\"];
}
// Do not treat an arbitrary directory selected during setup as a new
// installation. Only a previously empty directory can be scanned without
// an EXE baseline. For other locations remember the manual picker start.
static void rememberSetupFolder(Run *s,Str path){
    if(s.finished||![s.spec[@"kind"]isEqual:@"installer"]||!dir(path))return;
    NSMutableDictionary *chosen=[@{@"browsed":path} mutableCopy];
    if(![path isEqual:s.spec[@"destination"]]&&path.pathComponents.count>=4&&
       [path isEqual:path.stringByResolvingSymlinksInPath]){
        NSError *error=nil;
        NSArray *contents=[FM()contentsOfDirectoryAtPath:path error:&error];
        if(contents&&!error&&(!contents.count||(contents.count==1&&[contents.firstObject isEqual:@".DS_Store"])))
            chosen[@"emptyTarget"]=path;
    }
    s.chosenFolder=chosen;
    emit(@{@"kind":@"setupBrowsed",@"v":s.spec[@"installID"],@"path":path});
}
static Str copySetupFolder(Str path){
    Run *s=jobs[@"Installer"];
    if(!s||s.finished||!dir(path))return L(@"installer.closed");
    Str win=panelPath(path,s.spec[@"prefix"]);
    if(!win.length||win.length>=260)return L(@"installer.shortPath");
    if(![installerIO(@"copy",win)isEqual:@"1"])return L(@"installer.copyError");
    rememberSetupFolder(s,path);return L(@"installer.copied");
}
static NSArray *panelArgs(Dict spec){
    NSArray *args=spec[@"args"];Str exe=args.firstObject,launcher=join(res(),@"VelaSetup.exe");
    if(!has(launcher)||!exe.length)return nil;
    NSMutableArray *result=[@[launcher,[spec[@"nativePanels"]boolValue]?@"panels":@"folders"] mutableCopy];
    if([spec[@"kind"]isEqual:@"viewer"])result[1]=@"storefolders";
    if([spec[@"kind"]isEqual:@"game"]||[spec[@"kind"]isEqual:@"viewer"]){
        Str win=panelPath(string(spec[@"exe"]),spec[@"prefix"]);
        if(![win.pathExtension.lowercaseString isEqual:@"exe"])return nil;
        [result addObjectsFromArray:@[@"follow",win]];return result;
    }
    if(![spec[@"kind"]isEqual:@"installer"])return nil;
    if([exe isEqual:launcher]){
        [result addObjectsFromArray:[args subarrayWithRange:NSMakeRange(1,args.count-1)]];
    }else{
        if([exe isEqual:@"msiexec"])[result addObject:@"msi"];
        else{
            if(![exe isEqual:spec[@"source"]])return nil;
            Str win=panelPath(exe,spec[@"prefix"]);if(!win.length)return nil;
            [result addObjectsFromArray:@[@"plain",win]];
        }
        [result addObjectsFromArray:[args subarrayWithRange:NSMakeRange(1,args.count-1)]];
    }
    return result;
}
@interface VelaPanelActions:NSObject
@property(weak) NSSavePanel *panel;
@property BOOL useWine;
@end
@implementation VelaPanelActions
-(void)fallback:(id)sender{self.useWine=YES;[self.panel cancel:sender];}
@end
static NSSavePanel *makePanel(Run *s,unichar kind,Str suggestion,VelaPanelActions **target){
    BOOL folder=kind=='D';
    NSSavePanel *panel;
    if(kind=='S'){
        panel=NSSavePanel.savePanel;
        if(suggestion.length&&suggestion.length<256&&[suggestion isEqual:suggestion.lastPathComponent]&&
           [suggestion rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location==NSNotFound)
            panel.nameFieldStringValue=suggestion;
        panel.prompt=L(@"common.save");
    }else{
        NSOpenPanel *open=NSOpenPanel.openPanel;
        open.canChooseFiles=!folder;open.canChooseDirectories=folder||kind=='B';open.allowsMultipleSelection=NO;
        open.prompt=folder?L(@"folder.select"):kind=='B'?L(@"common.choose"):L(@"common.open");panel=open;
    }
    panel.canCreateDirectories=folder||kind=='B'||kind=='S';
    Str source=string(s.spec[@"source"]?:s.spec[@"exe"]).lastPathComponent;
    panel.message=[NSString stringWithFormat:@"%@  ·  %@",source,folder?L(@"dialog.folder"):kind=='B'?L(@"dialog.either"):kind=='S'?L(@"dialog.save"):L(@"dialog.open")];
    Str start=folder?string(s.chosenFolder[@"browsed"]?:s.spec[@"destination"]):@"";
    if(!dir(start))start=s.lastDirectory?:s.spec[@"cwd"];
    if(dir(start))panel.directoryURL=url(start);
    VelaPanelActions *actions=VelaPanelActions.new;actions.panel=panel;
    NSButton *fallback=[NSButton buttonWithTitle:L(@"dialog.wine") target:actions action:@selector(fallback:)];
    fallback.toolTip=L(@"dialog.wineHint");
    [fallback sizeToFit];
    panel.accessoryView=fallback;
    if([panel isKindOfClass:NSOpenPanel.class])((NSOpenPanel *)panel).accessoryViewDisclosed=YES;
    *target=actions;
    return panel;
}
static void sendPanelResult(Run *s,Str result){
    if(s.finished||!s.answers)return;
    NSData *line=bytes([result stringByAppendingString:@"\n"]);
    if(![s.answers writeData:line error:nil]){[s.answers closeAndReturnError:nil];s.answers=nil;}
}
#include "Folders.inc"
static __weak NSSavePanel *currentPanel;
static void showProgramPanel(Run *s,Str request){
    if(s.finished||!s.panelTask.running)return;
    if(![request hasPrefix:@"VLP1:"]||request.length<6){sendPanelResult(s,@"W");return;}
    if([request hasPrefix:@"VLP1:R"]){showWindowsFolder(s,[request substringFromIndex:6]);return;}
    if(![s.spec[@"nativePanels"]boolValue]||s.panel||currentPanel||NSApp.modalWindow){sendPanelResult(s,@"W");return;}
    unichar kind=[request characterAtIndex:5];
    if(kind!='D'&&kind!='B'&&kind!='S'&&kind!='O'){sendPanelResult(s,@"W");return;}
    VelaPanelActions *actions=nil;
    NSSavePanel *panel=makePanel(s,kind,[request substringFromIndex:6],&actions);
    if(!panel){sendPanelResult(s,@"W");return;}
    NSRunningApplication *prior=NSWorkspace.sharedWorkspace.frontmostApplication;
    s.panel=panel;currentPanel=panel;
    [NSApp activate];
    [panel beginWithCompletionHandler:^(NSModalResponse answer){
        if(currentPanel==panel)currentPanel=nil;
        if(s.panel!=panel)return;
        s.panel=nil;
        if(s.finished)return;
        Str result=@"W";
        if(answer==NSModalResponseOK){
            Str path=panel.URL.URLByStandardizingPath.path;
            Str win=panelPath(path,s.spec[@"prefix"]);
            if(win.length&&win.length<260){
                s.lastDirectory=panel.directoryURL.path;
                if(kind=='D'||(kind=='B'&&dir(path)))rememberSetupFolder(s,path);
                result=[@"P" stringByAppendingString:win];
            }else notice(L(@"dialog.path"));
        }else if(!actions.useWine&&answer==NSModalResponseCancel)result=@"C";
        sendPanelResult(s,result);
        if(NSApp.active&&prior&&!prior.terminated&&prior.processIdentifier!=getpid())[prior activateWithOptions:0];
    }];
    if(s.panel==panel)sendPanelResult(s,@"A");
#ifdef VELA_TEST
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-panels"])checkPresentedPanel(panel);
#endif
}
static void listenPanels(Run *s,NSFileHandle *input,NSFileHandle *reply){
    // Bound both the request size and the number of outstanding prompts.
    char chunk[4096];NSMutableData *data=NSMutableData.data;
    for(;;){@autoreleasepool{
        ssize_t n=read(input.fileDescriptor,chunk,sizeof(chunk));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        [data appendBytes:chunk length:n];
        for(;;){
            NSRange end=[data rangeOfData:bytes(@"\n") options:0 range:NSMakeRange(0,data.length)];
            if(!end.length)break;
            Str line=utf([data subdataWithRange:NSMakeRange(0,end.location)]);
            [data replaceBytesInRange:NSMakeRange(0,NSMaxRange(end)) withBytes:NULL length:0];
            if([line hasPrefix:@"VLP1:"])dispatch_async(dispatch_get_main_queue(),^{if(s.answers==reply)showProgramPanel(s,line);});
        }
        if(data.length>4096)break;
    }}
    [input closeAndReturnError:nil];
    dispatch_async(dispatch_get_main_queue(),^{
        if(s.answers!=reply)return;
        [reply closeAndReturnError:nil];s.answers=nil;[s.panel cancel:nil];s.panelTask=nil;
    });
}
static void watchPanelPipe(Run *s,NSTask *task,NSPipe *requests,NSFileHandle *reply){
    s.panelTask=task;s.answers=reply;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{@autoreleasepool{
        listenPanels(s,requests.fileHandleForReading,reply);
    }});
}
static void closePanels(Run *s){
    [s.answers closeAndReturnError:nil];s.answers=nil;
    [s.panel cancel:nil];s.panel=nil;
    // Closing the reply pipe asks a follow helper to exit. Sending
    // SIGTERM during Wine's process handshake can wedge the prefix.
    s.panelTask=nil;
}
// Keep the original command, client handoff, rendering environment and
// telemetry PID unchanged. Failure of the optional picker leaves Wine's UI.
static void followGamePanels(Run *s){
    if(s.finished)return;
    NSArray *args=panelArgs(s.spec);
    if(!args)return;
    closePanels(s);
    NSMutableDictionary *env=[s.spec[@"env"]mutableCopy];
    env[@"WINEDEBUG"]=@"-all";
    [env removeObjectsForKeys:@[@"MTL_HUD_ENABLED",@"MTL_HUD_LOG_ENABLED",@"WINE_COMPATDB"]];
    NSTask *task=process(s.spec[@"wine"],args,res(),env);
    NSPipe *requests=NSPipe.pipe,*responses=NSPipe.pipe;
    task.standardInput=responses;task.standardOutput=requests;
    NSFileHandle *reply=responses.fileHandleForWriting;
    fcntl(reply.fileDescriptor,F_SETNOSIGPIPE,1);
    if([task launchAndReturnError:nil])watchPanelPipe(s,task,requests,reply);
}

// Store launch tasks can finish as soon as a running client takes over.
// Keep only a folder bridge for the requested client, independent of any game.
static NSMutableDictionary<NSString *,Run *> *storeViewers;
static void connectStoreViewer(Dict spec){
    Str path=[spec[@"args"]firstObject],client=spec[@"client"];
    Str name=[client isEqual:@"Steam"]?@"steam.exe":@"epicgameslauncher.exe";
    if(![path.lastPathComponent.lowercaseString isEqual:name])return;
    if(!storeViewers)storeViewers=NSMutableDictionary.new;
    Run *old=storeViewers[client];
    if(old.panelTask.running&&[old.spec[@"exe"]isEqual:path]&&[old.spec[@"prefix"]isEqual:spec[@"prefix"]])return;
    if(old)closePanels(old);
    Run *bridge=Run.new;
    bridge.spec=@{@"kind":@"viewer",@"exe":path,@"args":@[path],@"wine":spec[@"wine"],
        @"prefix":spec[@"prefix"],@"env":spec[@"env"],@"nativePanels":@NO};
    storeViewers[client]=bridge;
    followGamePanels(bridge);
}
static void disconnectStoreViewers(void){
    for(Run *s in storeViewers.allValues)closePanels(s);
    [storeViewers removeAllObjects];
}

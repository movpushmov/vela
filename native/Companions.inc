// Companions are independent Windows processes. Never wrap the game's
// executable, acquire a second DXVK folder lock or attach telemetry to them.
static NSMutableDictionary<NSArray *,NSTask *> *companionTasks;

static Str companionStamp(Str path,Str mainPath){
    struct stat file,game;
    if(!path.isAbsolutePath||![path.pathExtension.lowercaseString isEqual:@"exe"]||
       stat(path.fileSystemRepresentation,&file)||!S_ISREG(file.st_mode))return @"";
    if(mainPath.length&&!stat(mainPath.fileSystemRepresentation,&game)&&
        file.st_dev==game.st_dev&&file.st_ino==game.st_ino)return @"";
    Dict meta=inspect(path);
    if(![meta[@"valid"]boolValue]||[meta[@"dll"]boolValue])return @"";
    return [NSString stringWithFormat:@"%d.%llu.%lld.%lld.%ld",file.st_dev,file.st_ino,file.st_size,
        (long long)file.st_mtimespec.tv_sec,file.st_mtimespec.tv_nsec];
}

static BOOL gameAlive(Run *s){
    if(!s||s.finished||jobs[s.key]!=s||s.pid<=1||![s.spec[@"kind"]isEqual:@"game"])return NO;
    if(![s.spec[@"watchChild"]boolValue]&&![s.spec[@"client"]length])return s.task.running;
    return kill(s.pid,0)==0;
}
static Str startCompanion(Run *s,Dict item,BOOL automatic){
    if(!gameAlive(s))return L(@"companion.openGame");
    Str path=string(item[@"path"]),exe=string(s.spec[@"exe"]);
    if(!exe.length||!safeToken(string(item[@"id"])))return L(@"companion.checkBoth");
    Str stamp=companionStamp(path,exe);
    if(!stamp.length)return L(@"companion.checkPath");
    if(![stamp isEqual:string(item[@"stamp"])])
        return [path.lastPathComponent stringByAppendingString:L(@"companion.changed")];
    Str prefix=s.spec[@"prefix"];
    NSArray *key=@[prefix.stringByResolvingSymlinksInPath,path.stringByResolvingSymlinksInPath];
    NSTask *current=companionTasks[key];
    if(current.running){
        if(!automatic)[[NSRunningApplication runningApplicationWithProcessIdentifier:current.processIdentifier] activateWithOptions:0];
        return @"";
    }
    // Keep the live server and CPU settings. Each tool runs from its own
    // directory and has no reason to inherit a game's HUD or graphics DLLs.
    Dict shared=s.spec[@"env"];
    NSMutableDictionary *env=[@{@"WINEPREFIX":prefix,@"WINEDEBUG":@"-all,err+all",
        @"WINEDLLOVERRIDES":@"winemenubuilder.exe=d"}mutableCopy];
    for(Str k in @[@"WINEMSYNC",@"WINENCPU",@"FEX_X87REDUCEDPRECISION",@"WINESERVER",@"WINEESYNC",@"WINEFSYNC"])
        if(shared[k])env[k]=shared[k];
    NSArray *args=item[@"args"]?:@[];
    if(![args isKindOfClass:NSArray.class]||args.count>128)return L(@"error.arguments");
    for(id arg in args)if(![arg isKindOfClass:NSString.class]||[arg length]>4096)return L(@"error.arguments");
    NSTask *task=process(s.spec[@"wine"],[@[path]arrayByAddingObjectsFromArray:args],path.stringByDeletingLastPathComponent,env);
    task.terminationHandler=^(NSTask *finished){
        dispatch_async(dispatch_get_main_queue(),^{
            if(companionTasks[key]==finished)[companionTasks removeObjectForKey:key];
            if(finished.terminationStatus!=0)notice([NSString stringWithFormat:L(@"error.programExit"),path.lastPathComponent,finished.terminationStatus]);
        });
    };
    NSError *err=nil;
    if(![task launchAndReturnError:&err])return errorText(err);
    if(!companionTasks)companionTasks=NSMutableDictionary.new;
    companionTasks[key]=task;
    if(!s.launchedCompanions)s.launchedCompanions=NSMutableSet.new;
    [s.launchedCompanions addObject:stamp];
    return @"";
}
// Launch relative to the tracked target PID. A delayed callback is valid
// only for that instance and only until the user launches the tool manually.
static void scheduleCompanions(Run *s,int pid){
    for(Dict item in s.spec[@"companions"]){
        NSInteger delay=item[@"delay"]?[item[@"delay"]integerValue]:2;
        if(delay<0||delay>120)continue;
        __weak Run *weak=s;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,delay*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            Run *live=weak;
            if(!live||live.pid!=pid||!gameAlive(live)||
               [live.launchedCompanions containsObject:string(item[@"stamp"])])return;
            Str problem=startCompanion(live,item,YES);
            if(problem.length)notice(problem);
        });
    }
}

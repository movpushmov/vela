// Lab only. The fixture verifies the user-cancel path including real Cocoa,
// the IPC connection and a real GetOpenFileNameW running under Wine.
static void checkProgramPanel(void){
    Str prefix=join(appdir(),@"Bottles/Metal");
    Str exe=join(home(),@"Panel cancel.exe");
    Dict env=@{@"WINEPREFIX":prefix,@"WINEDEBUG":@"-all",@"WINEDLLOVERRIDES":@"winemenubuilder.exe,mscoree,mshtml=d"};
    Dict spec=@{@"id":@"PanelLab",@"kind":@"installer",@"nativePanels":@YES,@"installID":uuid(),@"wine":join(res(),@"wine/bin/wine"),
        @"cwd":home(),@"prefix":prefix,@"env":env,@"source":exe,@"destination":@"",@"args":@[exe,@"appkit"]};
    if([NSProcessInfo.processInfo.arguments containsObject:@"--folder"]){
        Str folder=join(prefix,@"drive_c/Vela Folder Test/Открыть папку");
        Str app=join(home(),@"Open folder.exe");
        if(!has(app)||!mkdirp(folder))exit(81);
        NSMutableDictionary *job=[spec mutableCopy];
        job[@"nativePanels"]=@NO;job[@"kind"]=@"game";job[@"exe"]=app;
        [job removeObjectForKey:@"source"];
        job[@"args"]=@[app,@"S",@"C:\\Vela Folder Test\\Открыть папку"];
        Str error=launch(job);if(error.length)exit(82);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_SEC),dispatch_get_main_queue(),^{exit(83);});
        return;
    }
    if(!has(exe)||!has(join(prefix,@"system.reg")))exit(73);
    Run *sample=Run.new;sample.spec=spec;
    Str alternate=join(home(),uuid()).stringByResolvingSymlinksInPath;
    if(!mkdirp(alternate))exit(71);
    rememberSetupFolder(sample,alternate);
    if(![sample.chosenFolder[@"emptyTarget"]isEqual:alternate])exit(71);
    Dict baseline=installationSnapshot(spec);
    Str installed=join(alternate,@"New Game.exe");
    if(![FM()copyItemAtPath:exe toPath:installed error:nil])exit(71);
    NSMutableDictionary *withSelection=[spec mutableCopy];[withSelection addEntriesFromDictionary:sample.chosenFolder];
    if(![installedFiles(withSelection,baseline)containsObject:installed])exit(72);
    rememberSetupFolder(sample,alternate);
    if(sample.chosenFolder[@"emptyTarget"])exit(72);
    [FM()removeItemAtPath:installed error:nil];[FM()removeItemAtPath:alternate error:nil];
    VelaPanelActions *actions=nil;
    NSOpenPanel *folder=(id)makePanel(sample,'D',@"",&actions);
    if(folder.canChooseFiles||!folder.canChooseDirectories||!folder.canCreateDirectories||!folder.accessoryViewDisclosed)exit(74);
    NSSavePanel *save=makePanel(sample,'S',@"Пример.txt",&actions);
    if(![save.nameFieldStringValue isEqual:@"Пример.txt"]||!save.accessoryView)exit(75);
    if([NSProcessInfo.processInfo.arguments containsObject:@"--game"]){
        NSMutableDictionary *game=[spec mutableCopy];game[@"kind"]=@"game";game[@"exe"]=exe;
        [game removeObjectForKey:@"source"];spec=game;
    }
    Str problem=launch(spec);if(problem.length){fprintf(stderr,"%s\n",problem.UTF8String);exit(76);}
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_SEC),dispatch_get_main_queue(),^{exit(77);});
}
static void checkPresentedPanel(NSSavePanel *panel){
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,650*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        NSOpenPanel *open=(id)panel;
        if(!open.visible||!open.canChooseFiles||open.canChooseDirectories||!open.accessoryViewDisclosed)exit(78);
        NSButton *fallback=(id)open.accessoryView;
        if(![fallback isKindOfClass:NSButton.class]||![fallback.title isEqual:@"Окно Wine"]||!fallback.enabled)exit(79);
        fprintf(stderr,"AppKit visible, only accessory: %s\n",fallback.title.UTF8String);
        [panel cancel:nil];
    });
}

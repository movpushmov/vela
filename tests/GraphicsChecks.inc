// Vela Lab only. Exercise registration and recovery in a disposable Wine
// prefix. Both display drivers are disabled during this headless test.
static Str checkGraphicsPrefix(void) {
    Str root=home(),slot=nil,name=nil;
    for(Dict item in recommendations().allValues){
        if([item[@"textureLab"]boolValue]){
            slot=item[@"options"][@"prefix"];name=item[@"options"][@"exe"];break;
        }
    }
    if(!safeToken(slot) || !profileComponent(name) || ![root.lastPathComponent hasPrefix:@"Graphics-"] ||
       !directLayerPath(root) || ![FM()createDirectoryAtPath:root withIntermediateDirectories:NO
            attributes:@{NSFilePosixPermissions:@0700} error:nil])return @"Test root";
    Str prefix=join(join(appdir(),@"Bottles"),slot),wine=join(res(),@"wine/bin/wine");
    Str exe=join(join(appdir(),@"Games"),name);
    Str target=join(prefix,@"drive_c/windows/syswow64/d3d9.dll");
    Str saved=join(prefix,@"Vela-d3d9.marker"),receipt=join(prefix,@"Vela-window.marker");
    Str custom=join(exe.stringByDeletingLastPathComponent,@"d3d9.dll");
    Dict original=@{@"WINEPREFIX":prefix,@"WINEDEBUG":@"-all",@"HOME":root,
        @"WINEDLLOVERRIDES":@"winemenubuilder.exe,winemac.drv,winevela.drv,mscoree,mshtml=d"};
    NSMutableDictionary *plan=[@{@"kind":@"game",@"id":@"card",@"route":@"metal",@"backend":@"mtld3d",
        @"wine":wine,@"prefix":prefix,@"exe":exe,@"env":original}mutableCopy];
    @try{
        if(!mkdirp(prefix)||!mkdirp(exe.stringByDeletingLastPathComponent)||
           ![FM()copyItemAtPath:join(res(),@"VelaRun.exe") toPath:exe error:nil])return @"Graphics setup";
        if(!waitForUpgradeTask(process(wine,@[@"wineboot",@"-i"],prefix,original),90) ||
           !prefixIdle(prefix,30) || ![sha(limited(target,4096))isEqual:stockD3D9] ||
           ![windowDriverPreference(prefix)isEqual:@""])return @"Graphics bootstrap";
        if(configureGraphics(plan,NO).length || has(saved)||has(receipt))return @"Unexpected opt-in";
        NSMutableDictionary *enhanced=[original mutableCopy];
        [enhanced addEntriesFromDictionary:@{@"WINEDLLPATH":join(res(),@"TextureLayer"),
          @"VELA_TEXTURE_DIR":textureFolder(@"card"),@"VELA_TEXTURE_INTERPOLATE":@"2",
          @"VELA_TEXTURE_FRAMES_ONLY":@"1",@"VELA_TEXTURE_GAME":name,@"VELA_TEXTURE_FOCUS":@"keep"}];
        plan[@"env"]=enhanced;
        if(![bytes(@"custom")writeToFile:custom atomically:YES] || !configureGraphics(plan,NO).length ||
           has(receipt) || has(saved) || ![utf(limited(custom,32))isEqual:@"custom"] ||
           ![FM()removeItemAtPath:custom error:nil])return @"Game-local DLL protection";
        Str problem=configureGraphics(plan,NO);
        if(problem.length)return [@"Graphics enable — " stringByAppendingString:problem];
        if(![sha(limited(target,2097152))isEqual:layerD3D9] || ![sha(limited(saved,4096))isEqual:stockD3D9] ||
           !has(receipt) || ![windowDriverPreference(prefix)isEqual:@"vela,mac"])return @"Driver selection";
        if(configureGraphics(plan,NO).length)return @"Repeated launch";
        [enhanced removeObjectForKey:@"VELA_TEXTURE_FOCUS"];
        if(configureGraphics(plan,NO).length || has(receipt) || ![windowDriverPreference(prefix)isEqual:@""] ||
           ![sha(limited(target,2097152))isEqual:layerD3D9])return @"Restore window driver";
        plan[@"env"]=original;
        if(configureGraphics(plan,NO).length || has(saved) ||
           ![sha(limited(target,4096))isEqual:stockD3D9])return @"Restore renderer";
        if(installD3D9(prefix).length || ![bytes(@"other")writeToFile:target atomically:YES] ||
           restoreD3D9(prefix) || ![utf(limited(target,64))isEqual:@"other"] || !has(saved))
            return @"Protect unexpected replacement";
        return @"ok";
    }@finally{
        if(!has(prefix) || prefixIdle(prefix,15))[FM()removeItemAtPath:root error:nil];
    }
}

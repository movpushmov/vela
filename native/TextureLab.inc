// Opt-in test build. The signed Wine.app and the user's normal prefixes
// stay intact. Only a dedicated environment in Test Data can use the layer.
#ifdef VELA_TEXTURE_LAB
#import <VideoToolbox/VideoToolbox.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
static BOOL windowLayerAvailable(void) {
    // macOS canonicalizes the /private alias in temporary bundle paths.
    // Compare within the resolved resource directory, still rejecting
    // symlinks below it, including links in an architecture directory.
    Str layer=join(res().stringByResolvingSymlinksInPath,@"TextureLayer");
    for (Str name in @[@"aarch64-unix/winevela.so",@"aarch64-windows/winevela.drv",@"i386-windows/winevela.drv"]) {
        Str path=join(layer,name);
        if (![path isEqual:path.stringByResolvingSymlinksInPath] ||
            ![[FM() attributesOfItemAtPath:path error:nil].fileType isEqual:NSFileTypeRegular]) return NO;
    }
    return YES;
}
// The window driver uses an alternate Wine driver name. Only arrange it
// inside the validated, isolated Lab prefix. Never replace a user's choice.
static Str windowDriverPreference(Str prefix) {
    Str path=join(prefix,@"user.reg");
    if (![path isEqual:path.stringByResolvingSymlinksInPath]) return nil;
    Str text=utf(limited(path,16*1024*1024));
    if (![text hasPrefix:@"WINE REGISTRY Version 2"]) return nil;
    BOOL section=NO;
    for (Str line in [text componentsSeparatedByString:@"\n"]) {
        if ([line hasPrefix:@"["]) section=[line.lowercaseString hasPrefix:@"[software\\\\wine\\\\drivers]"];
        if (section && [line.lowercaseString hasPrefix:@"\"graphics\"="])
            return [line hasSuffix:@"=\"vela,mac\""]?@"vela,mac":nil;
    }
    return @"";
}
static BOOL installWindowFiles(Str prefix) {
    Dict files=@{@"system32":@[@"aarch64-windows",@"e8b5e84762e360467397b9789cc4bebaad41fd5115e8591738492507432d74a8"],
                 @"syswow64":@[@"i386-windows",@"ed6abb7f0a52b498c97e248c799334e4f566b9eca1db8a8ea53a7631e18aed76"]};
    for (Str sys in files) {
        Str source=join(join(join(res(),@"TextureLayer"),files[sys][0]),@"winevela.drv");
        Str dest=join(join(join(prefix,@"drive_c/windows"),sys),@"winevela.drv");
        NSData *file=limited(source,1048576);
        if (![dest isEqual:dest.stringByResolvingSymlinksInPath] || ![sha(file) isEqual:files[sys][1]]) return NO;
        if (!has(dest) && ![file writeToFile:dest options:NSDataWritingWithoutOverwriting error:nil]) return NO;
        if (![limited(dest,1048576) isEqual:file]) return NO;
    }
    return YES;
}
static BOOL spatialAvailable(void) {
    static dispatch_once_t once;
    static BOOL supported;
    dispatch_once(&once,^{
        id<MTLDevice> device=MTLCreateSystemDefaultDevice();
        supported=device && [MTLFXSpatialScalerDescriptor supportsDevice:device];
    });
    return supported;
}
static Str textureFolder(Str key) {
    if (!safeToken(key)) return nil;
    Str folder=join(join(appdir(),@"TextureLab"),key);
    return [folder isEqual:folder.stringByResolvingSymlinksInPath]?folder:nil;
}
static BOOL textureReady(void) {
    if (!VTSuperResolutionScalerConfiguration.isSupported) return NO;
    VTSuperResolutionScalerConfiguration *config=[[VTSuperResolutionScalerConfiguration alloc]
        initWithFrameWidth:288 frameHeight:288 scaleFactor:4 inputType:VTSuperResolutionScalerConfigurationInputTypeImage
        usePrecomputedFlow:NO qualityPrioritization:VTSuperResolutionScalerConfigurationQualityPrioritizationNormal
        revision:VTSuperResolutionScalerConfiguration.defaultRevision];
    return config && config.configurationModelStatus==VTSuperResolutionScalerConfigurationModelStatusReady;
}
static BOOL textureMode(Str key) {
    Str folder=textureFolder(key);
    return folder && [utf(limited(join(folder,@"mode"),8)) isEqual:@"1"];
}
static BOOL setTextureMode(Str key,BOOL on) {
    Str folder=textureFolder(key);
    return folder && mkdirp(folder) && [bytes(on?@"1":@"0") writeToFile:join(folder,@"mode") atomically:YES];
}
// A launch that opted into interpolation can temporarily bypass the
// complete history/flow pipeline. This flag is reset on every such launch.
static BOOL setFrameMode(Str key,Str mode) {
    if (![@[@"0",@"1",@"2"] containsObject:mode]) return NO;
    Str folder=textureFolder(key);
    return folder && [bytes(mode) writeToFile:join(folder,@"interpolate") atomically:YES];
}
static Str textureStats(Str key,NSDate *started) {
    Str folder=textureFolder(key);
    if (!folder) return @"";
    Str path=join(folder,@"stats.json");
    if (started) {
        NSDate *updated=[FM() attributesOfItemAtPath:path error:nil].fileModificationDate;
        // Leave the previous sample on disk. A new session must show its
        // own geometry, even if the first drawable has not arrived yet.
        if (!updated || [updated compare:started]==NSOrderedAscending || updated.timeIntervalSinceNow < -3) return @"";
    }
    return utf(limited(path,8192));
}
static Str prepareTextureLayer(Dict plan) {
    Str exe=string(plan[@"exe"]), prefix=string(plan[@"prefix"]), key=string(plan[@"id"]);
    Str name=exe.lastPathComponent.lowercaseString;
    Dict record=recommendations()[[@"exe/" stringByAppendingString:name]];
    Str profile=string(record[@"options"][@"prefix"]), folder=textureFolder(key);
    if (!folder || ![plan[@"backend"] isEqual:@"mtld3d"] || ![record[@"textureLab"] boolValue] || !profile.length ||
        ![plan[@"kind"] isEqual:@"game"] || [string(plan[@"client"]) length] ||
        ![plan[@"route"] isEqual:@"metal"] || ![prefix isEqual:join(join(appdir(),@"Bottles"),profile)] ||
        ![prefix isEqual:prefix.stringByResolvingSymlinksInPath] ||
        ![exe hasPrefix:[join(appdir(),@"Games") stringByAppendingString:@"/"]] || ![exe isEqual:exe.stringByResolvingSymlinksInPath] ||
        ![plan[@"env"][@"VELA_TEXTURE_DIR"] isEqual:folder] ||
        ![plan[@"env"][@"WINEDLLPATH"] isEqual:join(res(),@"TextureLayer")] ||
        [res() containsString:@":"] || !mkdirp(folder)) return L(@"texture.environment");
    Str focus=plan[@"env"][@"VELA_TEXTURE_FOCUS"];
    if (focus && (!windowLayerAvailable() || ![plan[@"env"][@"VELA_TEXTURE_GAME"] isEqual:name] ||
                  ![focus isEqual:previewRequested()?@"preview":@"keep"])) return L(@"frame.windowError");
    for (Str file in [FM() contentsOfDirectoryAtPath:exe.stringByDeletingLastPathComponent error:nil])
        if ([file.lowercaseString isEqual:@"d3d9.dll"]) return L(@"texture.custom");
    Str target=join(prefix,@"drive_c/windows/syswow64/d3d9.dll");
    Str saved=join(prefix,@"Vela-d3d9.marker");
    NSData *dll=limited(join(res(),@"TextureLayer/native/d3d9.dll"),2097152);
    NSData *current=limited(target,2097152);
    Str expected=@"07013fa1a5f932905404ad75cd88a75d5c6e4814b3950136fda63ec8c60d77ef";
    Str marker=@"cf24adbab57f9ef5a35835a3a4e6ca2198ce68cffa3ae6edb31fe70975d94b54";
    if (![target isEqual:target.stringByResolvingSymlinksInPath] || ![sha(dll) isEqual:expected] ||
        ![sha(limited(join(res(),@"TextureLayer/i386-windows/mtld3d.dll"),524288))
           isEqual:@"bbc7a1e89adecca32fc569283d0e8c18ebbd4f7fab89946a4d7a4a1a3da4d8ee"])
        return L(@"texture.environment");
    if (![current isEqual:dll]) {
        if (![sha(current) isEqual:marker]) return L(@"texture.custom");
        if (!has(saved) && ![current writeToFile:saved options:NSDataWritingWithoutOverwriting error:nil])
            return L(@"texture.environment");
        if (![sha(limited(saved,4096)) isEqual:marker] || ![dll writeToFile:target atomically:YES])
            return L(@"texture.environment");
    }
    Str mode=plan[@"env"][@"VELA_TEXTURE_INTERPOLATE"];
    if (mode && !setFrameMode(key,mode)) return L(@"frame.compareError");
    if (!setTextureMode(key,textureMode(key))) return L(@"texture.environment");
    return @"";
}
#endif

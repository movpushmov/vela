// The graphics layer runs only in dedicated, catalogued Metal prefixes.
// The optional QA build also confines its game files to its own library.
#import <VideoToolbox/VideoToolbox.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
// Foundation may shorten the system's private var and tmp directories
// when resolving an existing file. Still reject all links inside the path.
static BOOL directLayerPath(Str path) {
    if (!path.isAbsolutePath) return NO;
    Str resolved=path.stringByResolvingSymlinksInPath;
    if ([path isEqual:resolved]) return YES;
    NSArray *parts=resolved.pathComponents;
    return parts.count>2 && ([parts[1] isEqual:@"var"] || [parts[1] isEqual:@"tmp"]) &&
        [path isEqual:[@"/private" stringByAppendingString:resolved]];
}
static BOOL driverMatches(Str name,Str expected) {
    Str root=join(res().stringByResolvingSymlinksInPath,@"TextureLayer/aarch64-unix");
    Str path=join(root,name);
    return expected.length==64 && directLayerPath(path) &&
        [sha(limited(path,32*1024*1024)) isEqual:expected];
}
static BOOL rendererAvailable(void) {
    // Avoid hashing several megabytes on each library redraw. The digest
    // is checked again immediately before preparing each launch.
    static dispatch_once_t once;
    static BOOL valid;
    dispatch_once(&once,^{valid=driverMatches(@"mtld3d.so",VELA_RENDER_SHA256);});
    return valid;
}
static BOOL windowLayerAvailable(void) {
    // macOS canonicalizes the /private alias in temporary bundle paths.
    // Compare within the resolved resource directory, still rejecting
    // symlinks below it, including links in an architecture directory.
    Str layer=join(res().stringByResolvingSymlinksInPath,@"TextureLayer");
    for (Str name in @[@"aarch64-unix/winevela.so",@"aarch64-windows/winevela.drv",@"i386-windows/winevela.drv"]) {
        Str path=join(layer,name);
        if (!directLayerPath(path) ||
            ![[FM() attributesOfItemAtPath:path error:nil].fileType isEqual:NSFileTypeRegular]) return NO;
    }
    static dispatch_once_t once;
    static BOOL valid;
    dispatch_once(&once,^{valid=driverMatches(@"winevela.so",VELA_WINDOW_SHA256);});
    return valid;
}
// The window driver uses an alternate Wine driver name. Only arrange it
// inside the validated, dedicated prefix. Never replace a user's choice.
static Str windowDriverPreference(Str prefix) {
    Str path=join(prefix,@"user.reg");
    if (!directLayerPath(path)) return nil;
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
        if (!directLayerPath(dest) || ![sha(file) isEqual:files[sys][1]]) return NO;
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
    return directLayerPath(folder)?folder:nil;
}
static VTSuperResolutionScalerConfiguration *textureModel(void) {
    static VTSuperResolutionScalerConfiguration *config;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        if (!VTSuperResolutionScalerConfiguration.isSupported) return;
        config=[[VTSuperResolutionScalerConfiguration alloc]
            initWithFrameWidth:288 frameHeight:288 scaleFactor:4 inputType:VTSuperResolutionScalerConfigurationInputTypeImage
            usePrecomputedFlow:NO qualityPrioritization:VTSuperResolutionScalerConfigurationQualityPrioritizationNormal
            revision:VTSuperResolutionScalerConfiguration.defaultRevision];
    });
    return config;
}
static BOOL textureReady(void) {
    return textureModel().configurationModelStatus==VTSuperResolutionScalerConfigurationModelStatusReady;
}
static BOOL textureDownloading,textureFailed;
static Str textureStatus(void) {
    if (!textureModel()) return @"unsupported";
    if (textureReady()) return @"ready";
    if (textureDownloading || textureModel().configurationModelStatus==VTSuperResolutionScalerConfigurationModelStatusDownloading)
        return @"downloading";
    return textureFailed?@"failed":@"available";
}
static void downloadTextureModel(void) {
    // Called only by the model download button. A background launch must
    // never trigger a network request, even on a new machine.
    Str state=textureStatus();
    if (![state isEqual:@"available"] && ![state isEqual:@"failed"]) return;
    textureDownloading=YES;
    [textureModel() downloadConfigurationModelWithCompletionHandler:^(NSError *error){
        dispatch_async(dispatch_get_main_queue(),^{
            textureDownloading=NO;
            textureFailed=error!=nil || !textureReady();
            emit(@{@"kind":@"textureModel",@"v":textureStatus()});
        });
    }];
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
static Str const layerD3D9=@"07013fa1a5f932905404ad75cd88a75d5c6e4814b3950136fda63ec8c60d77ef";
static Str const stockD3D9=@"cf24adbab57f9ef5a35835a3a4e6ca2198ce68cffa3ae6edb31fe70975d94b54";

// A launch never writes to the game directory. Only a known Mach9
// placeholder can be replaced, and only for the selected private profile.
static Str installD3D9(Str prefix) {
    Str target=join(prefix,@"drive_c/windows/syswow64/d3d9.dll");
    Str saved=join(prefix,@"Vela-d3d9.marker");
    NSData *dll=limited(join(res(),@"TextureLayer/native/d3d9.dll"),2097152);
    NSData *current=limited(target,2097152);
    if (!directLayerPath(target) || ![sha(dll) isEqual:layerD3D9] ||
        ![sha(limited(join(res(),@"TextureLayer/i386-windows/mtld3d.dll"),524288))
           isEqual:@"bbc7a1e89adecca32fc569283d0e8c18ebbd4f7fab89946a4d7a4a1a3da4d8ee"])
        return L(@"texture.environment");
    if (has(saved) && (!directLayerPath(saved) || ![sha(limited(saved,4096)) isEqual:stockD3D9]))
        return L(@"texture.custom");
    if (![current isEqual:dll]) {
        if (![sha(current) isEqual:stockD3D9]) return L(@"texture.custom");
        if (!directLayerPath(saved)) return L(@"texture.environment");
        if (!has(saved) && ![current writeToFile:saved options:NSDataWritingWithoutOverwriting error:nil])
            return L(@"texture.environment");
        if (![sha(limited(saved,4096)) isEqual:stockD3D9] || ![dll writeToFile:target atomically:YES])
            return L(@"texture.environment");
    }
    return @"";
}
static BOOL restoreD3D9(Str prefix) {
    Str saved=join(prefix,@"Vela-d3d9.marker");
    Str target=join(prefix,@"drive_c/windows/syswow64/d3d9.dll");
    if (!has(saved)) return YES;
    if (!directLayerPath(saved) || !directLayerPath(target)) return NO;
    NSData *stock=limited(saved,4096);
    if (![sha(stock) isEqual:stockD3D9]) return NO;
    NSData *current=limited(target,2097152);
    if (![stock isEqual:current]) {
        if (![sha(current) isEqual:layerD3D9] || ![stock writeToFile:target atomically:YES]) return NO;
    }
    if (![stock isEqual:limited(target,4096)] || ![stock isEqual:limited(saved,4096)]) return NO;
    return [FM() removeItemAtPath:saved error:nil];
}
static BOOL graphicsPrefix(Dict plan) {
    Str name=string(plan[@"exe"]).lastPathComponent.lowercaseString;
    if (!name.length || ![plan[@"kind"] isEqual:@"game"] || [string(plan[@"client"]) length]) return NO;
    Dict record=recommendations()[[@"exe/" stringByAppendingString:name]];
    Str profile=string(record[@"options"][@"prefix"]), prefix=string(plan[@"prefix"]);
    return [record[@"textureLab"] boolValue] && safeToken(profile) &&
        [prefix isEqual:join(join(appdir(),@"Bottles"),profile)] && directLayerPath(prefix);
}
static Str prepareTextureLayer(Dict plan) {
    Str exe=string(plan[@"exe"]), prefix=string(plan[@"prefix"]), key=string(plan[@"id"]);
    Str name=exe.lastPathComponent.lowercaseString;
    Str folder=textureFolder(key);
    if (!folder || !graphicsPrefix(plan) || ![plan[@"backend"] isEqual:@"mtld3d"] ||
        ![plan[@"route"] isEqual:@"metal"] ||
#ifdef VELA_TEXTURE_LAB
        ![exe hasPrefix:[join(appdir(),@"Games") stringByAppendingString:@"/"]] ||
#endif
        !exe.isAbsolutePath || !directLayerPath(exe) ||
        ![[FM() attributesOfItemAtPath:exe error:nil].fileType isEqual:NSFileTypeRegular] ||
        !driverMatches(@"mtld3d.so",VELA_RENDER_SHA256) ||
        ![plan[@"env"][@"VELA_TEXTURE_DIR"] isEqual:folder] ||
        ![plan[@"env"][@"WINEDLLPATH"] isEqual:join(res(),@"TextureLayer")] ||
        [res() containsString:@":"] || !mkdirp(folder)) return L(@"texture.environment");
    Str focus=plan[@"env"][@"VELA_TEXTURE_FOCUS"];
    if (focus && (!windowLayerAvailable() || !driverMatches(@"winevela.so",VELA_WINDOW_SHA256) || ![plan[@"env"][@"VELA_TEXTURE_GAME"] isEqual:name] ||
                  ![focus isEqual:previewRequested()?@"preview":@"keep"])) return L(@"frame.windowError");
    for (Str file in [FM() contentsOfDirectoryAtPath:exe.stringByDeletingLastPathComponent error:nil])
        if ([file.lowercaseString isEqual:@"d3d9.dll"]) return L(@"texture.custom");
    Str problem=installD3D9(prefix);
    if (problem.length) return problem;
    Str mode=plan[@"env"][@"VELA_TEXTURE_INTERPOLATE"];
    if (mode && !setFrameMode(key,mode)) return L(@"frame.compareError");
    if (!setTextureMode(key,textureMode(key))) return L(@"texture.environment");
    return @"";
}

// Opt-in test build. The signed Wine.app and the user's normal prefixes
// stay intact. Only a dedicated environment in Test Data can use the layer.
#ifdef VELA_TEXTURE_LAB
#import <VideoToolbox/VideoToolbox.h>
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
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
static Str textureStats(Str key,NSDate *started) {
    Str folder=textureFolder(key);
    if (!folder) return @"";
    Str path=join(folder,@"stats.json");
    if (started) {
        NSDate *updated=[FM() attributesOfItemAtPath:path error:nil].fileModificationDate;
        // Leave the previous sample on disk. A new session must show its
        // own geometry, even if the first drawable has not arrived yet.
        if (!updated || [updated compare:started]==NSOrderedAscending) return @"";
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
    if (!setTextureMode(key,textureMode(key))) return L(@"texture.environment");
    return @"";
}
#endif

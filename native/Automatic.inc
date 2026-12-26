// Wine's standard desktop uses the macOS desktop size in points. Read the
// screen that contains the window at launch, including on scaled displays.
static Dict currentDesktop(void){
    if(!NSApp)return @{};
    NSScreen *screen=window.screen?:NSScreen.mainScreen;
    if(!screen)return @{};
    NSSize size=screen.frame.size;
    CGDirectDisplayID display=[screen.deviceDescription[@"NSScreenNumber"]unsignedIntValue];
    CGDisplayModeRef mode=CGDisplayCopyDisplayMode(display);
    double hz=mode?CGDisplayModeGetRefreshRate(mode):0;
    if(mode)CGDisplayModeRelease(mode);
    return @{@"width":@(lrint(size.width)),@"height":@(lrint(size.height)),@"hz":@(lrint(hz))};
}
// A read-only preflight. The staged DLL transaction still checks the files
// under its own lock when the launch actually happens.
static BOOL canStageDXVK(Str exe){
    if(!exe.isAbsolutePath||![exe.pathExtension.lowercaseString isEqual:@"exe"])return NO;
    Str folder=exe.stringByDeletingLastPathComponent.stringByResolvingSymlinksInPath;
    if(![FM() isWritableFileAtPath:folder]||!regular(exe))return NO;
    if([@[@"system32",@"syswow64",@"winsxs",@"steam"]containsObject:folder.lastPathComponent.lowercaseString]||
       [folder.lowercaseString containsString:@"/launcher/portal/binaries/"])return NO;
    NSArray *names=[FM()contentsOfDirectoryAtPath:folder error:nil];
    if(!names)return NO;
    NSMutableSet *found=NSMutableSet.new;
    for(Str name in names){
        Str key=name.lowercaseString;
        BOOL main=[key isEqual:@"d3d11.dll"];
        if(!main&&![key isEqual:@"d3d10core.dll"])continue;
        if([found containsObject:key])return NO;
        [found addObject:key];
        Str path=join(folder,name);
        if(!regular(path))return NO;
        Str mark=fingerprint(path);
        if(main?(![mark hasSuffix:stockHash]&&![mark hasSuffix:fixedHash]):![mark hasSuffix:coreHash])return NO;
    }
    return YES;
}

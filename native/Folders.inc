// Accept only a drive-rooted path to a real directory. Never pass a
// Windows command line, URL, arbitrary file or app bundle to Launch Services.
static Str viewerFolder(Str prefix,Str win){
    if(!prefix.isAbsolutePath||win.length<3||win.length>1023||
       [win characterAtIndex:1]!=':'||[win characterAtIndex:2]!='\\')return nil;
    unichar letter=[win characterAtIndex:0];
    if(!((letter>='A'&&letter<='Z')||(letter>='a'&&letter<='z')))return nil;
    Str suffix=[win substringFromIndex:3];
    if([suffix rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].length||
       [suffix rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"/:*?\"<>|"]].length)return nil;
    Str mapping=join(join(prefix,@"dosdevices"),[win substringToIndex:2].lowercaseString);
    if(!dir(mapping))return nil;
    Str folder=mapping.stringByResolvingSymlinksInPath;
    for(Str part in [suffix componentsSeparatedByString:@"\\"]){
        if(!part.length)continue;
        if([part isEqual:@"."]||[part isEqual:@".."])return nil;
        folder=join(folder,part);
    }
    folder=folder.stringByResolvingSymlinksInPath;
    if(!dir(folder)||[NSWorkspace.sharedWorkspace isFilePackageAtPath:folder])return nil;
    return folder;
}
static void showWindowsFolder(Run *s,Str win){
    Str folder=viewerFolder(s.spec[@"prefix"],win);
    if(!folder){sendPanelResult(s,@"W");return;}
    NSFileHandle *channel=s.answers;
    __block BOOL answered=NO;
    void (^reply)(BOOL)=^(BOOL opened){
        if(answered||s.finished||channel!=s.answers)return;
        answered=YES;
        sendPanelResult(s,opened?@"Y":@"W");
    };
    // A stalled file viewer must not leave the Windows helper waiting.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC),dispatch_get_main_queue(),^{reply(NO);});
    openViewerFolder(folder,^(BOOL ok,NSError *error){
#ifdef VELA_TEST
        if([NSProcessInfo.processInfo.arguments containsObject:@"--folder"])
            fprintf(stderr,"Folder viewer=%s opened=%d path=%s\n",viewerTitle().UTF8String,ok,folder.UTF8String);
#endif
        reply(ok);
    });
}

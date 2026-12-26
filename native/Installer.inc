// Installer file observations stay local. Never follow the symlinks from a Wine
// home or Steam library into unrelated parts of the user's Mac.
static Str installBase(void){return join(home(),@"Games/Vela");}
static Str setupName(Str value){
    NSCharacterSet *invalid=[NSCharacterSet characterSetWithCharactersInString:@"\\/:*?\"<>|\n\r\t"];
    Str result=[[value componentsSeparatedByCharactersInSet:invalid]componentsJoinedByString:@" "];
    result=[result stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" .\t\n\r"]];
    if(result.length>90)result=[result substringWithRange:[result rangeOfComposedCharacterSequencesForRange:NSMakeRange(0,90)]];
    if(!result.length||[result rangeOfString:@"^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\.|$)" options:NSCaseInsensitiveSearch|NSRegularExpressionSearch].length)return @"";
    return result;
}
static Str setupCheck(Str dest,BOOL allowExisting){
    Str base=dest.stringByDeletingLastPathComponent,leaf=dest.lastPathComponent;
    if(!dest.isAbsolutePath||![dest isEqual:join(base,leaf)]||![leaf isEqual:setupName(leaf)]||!leaf.length||[dest.pathComponents containsObject:@".."]||[dest.pathComponents containsObject:@"."])return L(@"installer.folderName");
    if(dest.length>245||[dest rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"\\:*?\"<>|\n\r\t"]].length)return L(@"installer.shortPath");
    if(!dir(base)&&![base isEqual:installBase()])return L(@"installer.parentUnavailable");
    struct stat st;
    if(!lstat(dest.fileSystemRepresentation,&st)){
        if(!S_ISDIR(st.st_mode))return L(@"installer.occupied");
        NSArray *files=[FM()contentsOfDirectoryAtPath:dest error:nil];
        if(!files||![FM()isWritableFileAtPath:dest])return L(@"installer.noAccess");
        if(files.count&&!allowExisting)return @"occupied";
    }else if(dir(base)&&![FM()isWritableFileAtPath:base])return L(@"installer.readOnly");
    return @"";
}
static Str prepareInstallation(Dict spec){
    Str prefix=spec[@"prefix"],dest=string(spec[@"destination"]);
    if(![prefix isEqual:join(appdir(),@"Bottles/Metal")])return L(@"installer.requiresMach9");
    if(![join(prefix,@"dosdevices/z:").stringByResolvingSymlinksInPath isEqual:@"/"])return L(@"installer.driveZ");
    if(!dest.length)return @"";
    Str error=setupCheck(dest,[spec[@"allowExisting"]boolValue]);
    if(error.length)return [error isEqual:@"occupied"]?L(@"installer.newFiles"):error;
    if(!mkdirp(dest)||![FM()isWritableFileAtPath:dest])return L(@"installer.createFolder");
    return @"";
}
static BOOL installCandidate(Str path){
    Str name=path.lastPathComponent.lowercaseString;
    if(![name hasSuffix:@".exe"])return NO;
    return ![name rangeOfString:@"^(unins|uninst|uninstall|is-.*\\.tmp|vc_?redist|vcrun|dxsetup|dxwebsetup|dotnet|directx|oalinst|physx|ue[45]prereq|unitycrash|crash|setup([._-]|[0-9])|install(er)?\\.|javaw?\\.|steam(webhelper)?\\.|epicgameslauncher\\.|easyanticheat|beservice|reporter\\.)" options:NSRegularExpressionSearch].length;
}
static void collectSetups(Str root,BOOL cdrive,NSMutableDictionary *items){
    if(!dir(root))return;
    NSDirectoryEnumerator *it=[FM()enumeratorAtPath:root];NSUInteger visited=0;
    for(Str rel in it){@autoreleasepool{
        if(++visited>100000||items.count>=8000)break;
        Str name=rel.lastPathComponent.lowercaseString;
        NSDictionary *attrs=it.fileAttributes;
        if([attrs.fileType isEqual:NSFileTypeSymbolicLink]){[it skipDescendants];continue;}
        if([attrs.fileType isEqual:NSFileTypeDirectory]){
            if(it.level>16||[name hasPrefix:@"."]||[@[@"temp",@"tmp",@"steamapps",@"$recycle.bin",@"redist",@"_commonredist",@"__installer"] containsObject:name]||
               (cdrive&&it.level==1&&[@[@"windows",@"programdata",@"users"]containsObject:name]))[it skipDescendants];
            continue;
        }
        if(![attrs.fileType isEqual:NSFileTypeRegular]||!installCandidate(name))continue;
        Str full=join(root,rel);
        items[full]=@[attrs[NSFileSystemFileNumber]?:@0,@(attrs.fileSize),attrs.fileModificationDate?:NSDate.distantPast];
    }}
}
static Dict installationSnapshot(Dict spec){
    Str drive=join(spec[@"prefix"],@"drive_c"),target=string(spec[@"destination"]);
    NSMutableDictionary *files=NSMutableDictionary.dictionary;
    if(target.length)collectSetups(target,NO,files);
    Str extra=string(spec[@"emptyTarget"]);
    if(extra.length&&[extra isEqual:extra.stringByResolvingSymlinksInPath])collectSetups(extra,NO,files);
    collectSetups(drive,YES,files);
    Str local=join(join(drive,@"users"),NSUserName());
    for(Str suffix in @[@"AppData/Local",@"AppData/Roaming",@"Games"]){
        Str p=join(local,suffix);
        if([p.stringByResolvingSymlinksInPath hasPrefix:[drive.stringByResolvingSymlinksInPath stringByAppendingString:@"/"]])collectSetups(p,NO,files);
    }
    return files;
}
static Dict recentSpec,recentBefore;
static NSArray *installedFiles(Dict spec,Dict before){
    Dict after=installationSnapshot(spec);
    NSMutableArray *paths=NSMutableArray.array;
    for(Str p in after){
        if([after[p]isEqual:before[p]]||[p isEqual:spec[@"source"]])continue;
        if([inspect(p)[@"valid"]boolValue])[paths addObject:p];
        if(paths.count>=128)break;
    }
    Str base=string(spec[@"destination"]);
    return [paths sortedArrayUsingComparator:^NSComparisonResult(Str a,Str b){
        BOOL a1=base.length&&[a hasPrefix:[base stringByAppendingString:@"/"]],b1=base.length&&[b hasPrefix:[base stringByAppendingString:@"/"]];
        if(a1!=b1)return a1?NSOrderedAscending:NSOrderedDescending;
        BOOL ax=has(join(a.stringByDeletingLastPathComponent,@"UnityPlayer.dll")),bx=has(join(b.stringByDeletingLastPathComponent,@"UnityPlayer.dll"));
        if(ax!=bx)return ax?NSOrderedAscending:NSOrderedDescending;
        if(a.pathComponents.count!=b.pathComponents.count)return a.pathComponents.count<b.pathComponents.count?NSOrderedAscending:NSOrderedDescending;
        return [a localizedStandardCompare:b];
    }];
}
static Str installerIO(Str op,Str v){
    if([op isEqual:@"file"])return regular(v.stringByResolvingSymlinksInPath)?@"1":@"0";
    if([op isEqual:@"name"])return setupName(v);
    if([op isEqual:@"check"])return setupCheck(v,NO);
    if([op isEqual:@"copy"]){NSPasteboard *board=NSPasteboard.generalPasteboard;[board clearContents];return [board setString:v forType:NSPasteboardTypeString]?@"1":@"0";}
    if([op isEqual:@"space"]){
        Str p=v;while(p.length>1&&!dir(p))p=p.stringByDeletingLastPathComponent;
        NSNumber *space=[FM()attributesOfFileSystemForPath:p error:nil][NSFileSystemFreeSize];
        return space?[NSByteCountFormatter stringFromByteCount:space.longLongValue countStyle:NSByteCountFormatterCountStyleFile]:@"";
    }
    if([op isEqual:@"rescan"]){
        Dict spec=recentSpec,before=recentBefore;
        if(!spec||![spec[@"installID"]isEqual:v]||!before)return @"0";
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{@autoreleasepool{
            emit(@{@"kind":@"setupScanned",@"v":v,@"paths":installedFiles(spec,before)});
        }});return @"1";
    }
    return @"";
}

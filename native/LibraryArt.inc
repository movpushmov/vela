// Resolve only the Steam art paths on the Wine drive. The page gets an
// opaque resource identifier, never a file URL or a path supplied by JS.
static NSMutableDictionary<Str,Str> *steamImages;
static Str steamImageKey(Str prefix,Str app,BOOL icon){
    if(!prefix.isAbsolutePath||!positive(app,YES))return @"";
    Str root=join(prefix,@"drive_c/Program Files (x86)/Steam/appcache/librarycache");
    Str folder=join(root,app);
    Str slot=[folder stringByAppendingString:icon?@"/icon":@"/cover"];
    static NSMutableDictionary<Str,Dict> *entries;
    if(!entries){entries=NSMutableDictionary.new;steamImages=NSMutableDictionary.new;}
    Dict saved=entries[slot];
    if(saved&&[saved[@"date"] timeIntervalSinceNow]>-30)return saved[@"key"];
    NSArray *files=icon?[FM() contentsOfDirectoryAtPath:folder error:nil]:@[@"library_hero.jpg",@"header.jpg",@"library_600x900.jpg"];
    Str key=@"";
    for(Str name in files){
        if(icon&&(name.length!=44||[name rangeOfString:@"^[0-9A-Fa-f]{40}\\.jpg$" options:NSRegularExpressionSearch].location==NSNotFound))continue;
        Str candidate=join(folder,name);
        NSDictionary *info=[FM() attributesOfItemAtPath:candidate error:nil];
        if(![info.fileType isEqual:NSFileTypeRegular]||info.fileSize<8||info.fileSize>16777216)continue;
        key=[saved[@"key"] length]?saved[@"key"]:uuid();
        steamImages[key]=candidate;
        break;
    }
    if(!key.length&&saved)[steamImages removeObjectForKey:saved[@"key"]];
    entries[slot]=@{@"key":key,@"date":NSDate.date};
    return key;
}

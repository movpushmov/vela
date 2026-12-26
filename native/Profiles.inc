// A local catalog is data only. Never read profiles from a game or the working
// directory. A rule cannot add tools, shell commands, or environment variables.
static BOOL profileComponent(Str s){
    return s.length && s.length<=180 && ![s isEqual:@"."] && ![s isEqual:@".."] &&
        [s isEqual:s.lastPathComponent] && [s rangeOfCharacterFromSet:
            [NSCharacterSet characterSetWithCharactersInString:@"\\/:;=\r\n"]].location==NSNotFound &&
        [s rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location==NSNotFound;
}
static BOOL userDataPath(Str relative){
    NSArray *parts=[relative componentsSeparatedByString:@"/"];
    if(parts.count<4||parts.count>12||![parts[0]isEqual:@"AppData"]||
       ![@[@"Local",@"LocalLow",@"Roaming"]containsObject:parts[1]])return NO;
    for(Str part in parts)if(!profileComponent(part))return NO;
    return YES;
}
static Dict parseCatalog(id catalog){
    if(![catalog isKindOfClass:NSDictionary.class]||![@1 isEqual:catalog[@"version"]]||
       ![catalog[@"rules"]isKindOfClass:NSArray.class]||[catalog[@"rules"]count]>2048)return nil;
    NSMutableDictionary *result=NSMutableDictionary.new;
    NSSet *text=[NSSet setWithArray:@[@"exe",@"store",@"appID",@"name",@"prefix",@"engine",@"windows",@"card",@"copy",@"saves"]];
    NSSet *numbers=[NSSet setWithArray:@[@"api",@"processors"]];
    NSSet *switches=[NSSet setWithArray:@[@"msync",@"fastX87",@"strictLocks",@"metalHud",@"windowModes"]];
    for(Dict rule in catalog[@"rules"]){
        if(![rule isKindOfClass:NSDictionary.class])return nil;
        for(Str field in rule){
            id x=rule[field];
            if([text containsObject:field]){
                if(![x isKindOfClass:NSString.class]||![x length]||[x length]>512)return nil;
            }else if([numbers containsObject:field]){
                if(![x isKindOfClass:NSNumber.class]||[x doubleValue]!=[x intValue]||CFGetTypeID((__bridge CFTypeRef)x)==CFBooleanGetTypeID())return nil;
            }else if([switches containsObject:field]){
                if(CFGetTypeID((__bridge CFTypeRef)x)!=CFBooleanGetTypeID())return nil;
            }else if([field isEqual:@"builtin"]||[field isEqual:@"disable"]){
                if(![x isKindOfClass:NSArray.class]||![x count]||[x count]>16)return nil;
                for(id dll in x)if(!safeToken(string(dll))||[dll length]>64||[dll containsString:@"."])return nil;
            }else if([field isEqual:@"sharedFolders"]){
                if(![x isKindOfClass:NSArray.class]||[x count]>16)return nil;
                for(id rel in x)if(!userDataPath(string(rel)))return nil;
            }else return nil;
        }
        Str exe=string(rule[@"exe"]),store=string(rule[@"store"]),aid=string(rule[@"appID"]),prefix=string(rule[@"prefix"]);
        if(!profileComponent(exe)||![exe.pathExtension.lowercaseString isEqual:@"exe"])return nil;
        BOOL service=store.length>0;
        if(service?(!([store isEqual:@"Steam"]?positive(aid,YES):([store isEqual:@"Epic Games"]&&safeToken(aid)))):aid.length>0)return nil;
        if(rule[@"card"]&&!safeToken(rule[@"card"]))return nil;
        if(rule[@"engine"]&&![@[@"metal",@"staging"]containsObject:rule[@"engine"]])return nil;
        if(rule[@"api"]&&([rule[@"api"]intValue]<8||[rule[@"api"]intValue]>12))return nil;
        if(rule[@"processors"]&&(service||[rule[@"processors"]intValue]<1||[rule[@"processors"]intValue]>32))return nil;
        if(prefix.length && (service||!safeToken(prefix)||[@[@"metal",@"staging",@"steamcmd",@"games"]containsObject:prefix.lowercaseString]))return nil;
        if(rule[@"windows"]&&(!prefix.length||![@[@"win7",@"win8",@"win81",@"win10",@"win11"]containsObject:rule[@"windows"]]))return nil;
        if(rule[@"sharedFolders"]&&!prefix.length)return nil;
        if(rule[@"windowModes"]&&!rule[@"processors"])return nil;
        if(rule[@"copy"]&&(service||!rule[@"card"]||prefix.length||!safeToken(rule[@"copy"])))return nil;
        if(rule[@"saves"]&&!userDataPath(rule[@"saves"]))return nil;
        if(service&&(rule[@"msync"]||rule[@"strictLocks"]||rule[@"fastX87"]))return nil;
        Str key=rule[@"card"]?[@"card/" stringByAppendingString:rule[@"card"]]:
            service?[NSString stringWithFormat:@"%@/%@",store,aid]:[@"exe/" stringByAppendingString:exe.lowercaseString];
        if(result[key])return nil;
        result[key]=rule;
    }
    return result;
}
static Dict profileCatalog(void){
    static Dict index;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        Str path=join(appdir(),@"Compatibility.json");
        index=has(path)?parseCatalog(decodeData(limited(path,1048576))):@{};
        if(!index)index=@{@"invalid":@YES};
    });
    return index;
}
static Str userFolder(Str prefix,Str rel){
    return join(join(join(prefix,@"drive_c/users"),NSUserName()),rel);
}
// Only explicit per-card copies under the private application directory are
// eligible. Never start a different save with a missing or incomplete copy.
static BOOL completeCopy(Str folder,Dict rule){
    Str key=string(rule[@"copy"]),exe=string(rule[@"exe"]),saves=string(rule[@"saves"]);
    if(!safeToken(key)||!profileComponent(exe)||![folder isEqual:join(join(appdir(),@"Trials"),key)]||
       ![utf(limited(join(folder,@"prepared-v1"),64))isEqual:@"v1"])return NO;
    for(Str rel in @[join(@"Game",exe),@"Prefix/system.reg",@"Prefix/user.reg"]){
        Str p=join(folder,rel);
        if(![p isEqual:p.stringByResolvingSymlinksInPath]||![FM() attributesOfItemAtPath:p error:nil].fileSize)return NO;
    }
    if(saves.length){
        Str save=userFolder(join(folder,@"Prefix"),saves);
        if(!userDataPath(saves)||![save isEqual:save.stringByResolvingSymlinksInPath]||!dir(save)||![FM()contentsOfDirectoryAtPath:save error:nil].count)return NO;
    }
    return YES;
}

// The bundled catalog is separate from local overrides. Only schema-checked
// options reach launch planning. No executable scripts, downloads or paths.
static Dict parseRecommendations(id data) {
    if (![data isKindOfClass:NSDictionary.class] || [data count]!=3 ||
        ![@1 isEqual:data[@"version"]] || CFGetTypeID((__bridge CFTypeRef)data[@"version"])==CFBooleanGetTypeID() ||
        ![@1 isEqual:data[@"revision"]] || CFGetTypeID((__bridge CFTypeRef)data[@"revision"])==CFBooleanGetTypeID() ||
        ![data[@"entries"] isKindOfClass:NSArray.class] ||
        ![data[@"entries"] count] || [data[@"entries"] count]>2048) return nil;
    NSMutableDictionary *index=NSMutableDictionary.new;
    NSSet *fields=[NSSet setWithArray:@[@"bits",@"confidence",@"description",@"options",@"textureLab"]];
    for (Dict entry in data[@"entries"]) {
        if (![entry isKindOfClass:NSDictionary.class] ||
            ![[NSSet setWithArray:entry.allKeys] isSubsetOfSet:fields] ||
            ![@[@32,@64] containsObject:entry[@"bits"]] ||
            ![@[@"tested",@"upstream",@"suggested"] containsObject:entry[@"confidence"]]) return nil;
        Dict opts=entry[@"options"], details=entry[@"description"];
        if (![details isKindOfClass:NSDictionary.class] || details.count!=2 ||
            !string(details[@"en"]).length || string(details[@"en"]).length>512 ||
            !string(details[@"ru"]).length || string(details[@"ru"]).length>512 ||
            ![opts isKindOfClass:NSDictionary.class] || !string(opts[@"name"]).length || !opts[@"api"] ||
            opts[@"card"] || opts[@"copy"] || opts[@"saves"] || opts[@"sharedFolders"]) return nil;
        Dict parsed=parseCatalog(@{@"version":@1,@"rules":@[opts]});
        if (parsed.count!=1) return nil;
        if (entry[@"textureLab"] && (CFGetTypeID((__bridge CFTypeRef)entry[@"textureLab"])!=CFBooleanGetTypeID()
            || ([entry[@"textureLab"] boolValue] && (opts[@"store"] || ![entry[@"confidence"] isEqual:@"tested"] ||
            ![entry[@"bits"] isEqual:@32] || ![opts[@"api"] isEqual:@9] ||
            ![opts[@"engine"] isEqual:@"metal"] || !opts[@"prefix"])))) return nil;
        Str key=parsed.allKeys.firstObject;
        if (index[key]) return nil;
        index[key]=entry;
    }
    return index;
}
static Dict recommendations(void) {
#ifdef VELA_TEXTURE_LAB
    static Dict index;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        index=parseRecommendations(decodeData(limited(join(res(),@"Compatibility.json"),1048576)));
        if (!index) index=@{@"invalid":@YES};
    });
    return index;
#else
    return @{};
#endif
}

// Bounded readers for the binary KeyValues cache and Windows paths.
typedef struct {const uint8_t *b;NSUInteger at,end;} Reader;
static uint32_t word(Reader *r){uint32_t n=0;if(r->at+4>r->end){r->at=r->end;return 0;}memcpy(&n,r->b+r->at,4);r->at+=4;return n;}
static Str ctext(Reader *r){
    if(r->at>=r->end)return nil;const uint8_t *p=r->b+r->at,*end=memchr(p,0,MIN(65536,r->end-r->at));
    if(!end){r->at=r->end;return nil;}r->at+=end-p+1;
    return [[NSString alloc]initWithBytes:p length:end-p encoding:NSUTF8StringEncoding];
}
static NSArray *keysAt(Reader r,NSUInteger n){
    if(n>150000||n>r.end-r.at)return nil;NSMutableArray *a=[NSMutableArray array];
    while(n--){Str s=ctext(&r);if(!s)return nil;[a addObject:s.lowercaseString];}return a;
}
static Dict kv(Reader *r,NSArray *keys,NSMutableSet *ids){
    NSMutableDictionary *out=[NSMutableDictionary dictionary];NSMutableArray *path=[NSMutableArray array];
    for(int i=0;i<200000&&r->at<r->end;i++){
        int t=r->b[r->at++];
        if(t==8){if(!path.count)break;[path removeLastObject];if(!ids&&!path.count)break;continue;}
        Str k=nil;
        if(keys){uint32_t idx=word(r);if(idx>=keys.count)break;k=keys[idx];}else k=ctext(r).lowercaseString;
        if(!k||path.count>48)break;
        if(t==0){[path addObject:k];continue;}
        Str v=nil;
        if(t==1)v=ctext(r);
        else if(t==2)v=@(word(r)).stringValue;
        else if(t==3||t==4||t==6)r->at+=4;
        else if(t==7||t==10)r->at+=8;
        else {r->at=r->end;break;}
        if(!v)continue;
        if(ids&&[path.lastObject isEqual:@"appids"]&&positive(v,YES))[ids addObject:v];
        if([path.lastObject isEqual:@"common"]&&[@[@"name",@"type",@"oslist"]containsObject:k])out[k]=v;
        if([k isEqual:@"executable"]&&!out[@"exe"]&&[path containsObject:@"launch"]&&[v.lowercaseString hasSuffix:@".exe"])out[@"exe"]=v;
    }
    return out;
}
static void metadata(NSData *d,NSMutableDictionary *out){
    Reader r={d.bytes,0,d.length};uint32_t ver=word(&r);word(&r);NSArray *keys=nil;
    if(ver==0x0756442a){
        r.at=16;uint32_t n=word(&r),len=word(&r),kn=word(&r),size=word(&r),payload=word(&r);
        NSUInteger table=44ull+len,base=table+size;if(base+payload>d.length||n>10000)return;
        keys=keysAt((Reader){r.b,table,base},kn);if(!keys)return;
        r.at=44;r.end=table;
        for(uint32_t i=0;i<n&&r.at+16<=table;i++){
            uint32_t ident=word(&r),off=word(&r),bytes=word(&r),summary=word(&r);r.at+=summary;
            if(bytes<=20||(uint64_t)off+bytes>payload)continue;
            Reader row={r.b,base+off+20,base+off+bytes};out[@(ident).stringValue]=kv(&row,keys,nil);
        }
    }else if(ver==0x07564428||ver==0x07564429){
        if(ver==0x07564429){uint32_t o=word(&r);if(word(&r)||o>=r.end)return;Reader k={r.b,o,r.end};int n=word(&k);keys=keysAt(k,n);if(!keys)return;}
        while(r.at+8<=r.end){uint32_t idn=word(&r),size=word(&r);if(!idn||size<=60||r.at+size>r.end)break;
            Reader entry={r.b,r.at+60,r.at+size};out[@(idn).stringValue]=kv(&entry,keys,nil);r.at+=size;}
    }
}
static NSArray *names(Str p){return [FM()contentsOfDirectoryAtPath:p error:nil]?:@[];}
static Str winPath(Str prefix,Str path){
    if(path.length<3||[path characterAtIndex:1]!=':')return nil;
    Str drive=[path substringToIndex:1].lowercaseString;
    if(![drive rangeOfCharacterFromSet:NSCharacterSet.lowercaseLetterCharacterSet].length)return nil;
    Str suffix=[[path substringFromIndex:2]stringByReplacingOccurrencesOfString:@"\\" withString:@"/"];
    if([suffix.pathComponents containsObject:@".."])return nil;
    Str base=[drive isEqual:@"c"]?join(prefix,@"drive_c"):join(join(prefix,@"dosdevices"),[drive stringByAppendingString:@":"]);
    return join(base,suffix).stringByResolvingSymlinksInPath;
}
static Str child(Str path,Str relative){
    Str s=[relative stringByReplacingOccurrencesOfString:@"\\" withString:@"/"];
    if(!path.length||!s.length||s.isAbsolutePath||[s.pathComponents containsObject:@".."]||[s containsString:@":"])return nil;
    Str full=join(path,s).stringByResolvingSymlinksInPath;
    return [full hasPrefix:[path.stringByResolvingSymlinksInPath stringByAppendingString:@"/"]]?full:nil;
}
static NSArray *programs(Str root){
    if(!root.length)return @[];
    NSDirectoryEnumerator *it=[FM() enumeratorAtPath:root];NSMutableArray *out=[NSMutableArray array];int n=0;
    for(Str p in it){
        if(++n>50000)break;Str name=p.lastPathComponent.lowercaseString;
        if(it.level>9||[@[@"windows",@"users",@"appdata",@"temp",@"tmp",@"steamapps",@"steam",@"programdata",@"$recycle.bin"]containsObject:name]){[it skipDescendants];continue;}
        if(![name hasSuffix:@".exe"]||[name rangeOfString:@"(unins|crash|redist|setup|cleaner|report|anticheat|vcrun|installer|prereq|diagnostic|directx|dotnet|oalinst|physx|steamwebhelper|epicgameslauncher)" options:NSRegularExpressionSearch].length)continue;
        if(regular(join(root,p)))[out addObject:join(root,p)];
    }
    return [out sortedArrayUsingComparator:^NSComparisonResult(Str a,Str b){
        BOOL x=has(join(a.stringByDeletingLastPathComponent,@"UnityPlayer.dll")),y=has(join(b.stringByDeletingLastPathComponent,@"UnityPlayer.dll"));
        if(x!=y)return x?NSOrderedAscending:NSOrderedDescending;return a.length<b.length?NSOrderedAscending:(a.length>b.length?NSOrderedDescending:[a compare:b]);}];
}
static NSArray *pairs(Str path){
    Str raw=utf(limited(path,4194304));
    NSRegularExpression *re=[NSRegularExpression regularExpressionWithPattern:@"\"([^\"\\r\\n]+)\"\\s*\"([^\"\\r\\n]*)\"" options:0 error:nil];
    NSMutableArray *v=[NSMutableArray array];
    for(NSTextCheckingResult *m in [re matchesInString:raw options:0 range:NSMakeRange(0,raw.length)]){
        Str k=[raw substringWithRange:[m rangeAtIndex:1]].lowercaseString,t=[[raw substringWithRange:[m rangeAtIndex:2]]stringByReplacingOccurrencesOfString:@"\\\\" withString:@"\\"];
        [v addObject:@[k,t]];
    }return v;
}
static Dict fields(Str path){NSMutableDictionary *d=[NSMutableDictionary dictionary];for(NSArray *kv in pairs(path))if(!d[kv[0]])d[kv[0]]=kv[1];return d;}
static Dict rowFor(Str bid,Str title,Str p,Dict store){
    return @{@"bottleID":bid,@"name":title,@"path":p,@"store":store,@"meta":inspect(p)};
}
static NSArray *scan(NSArray *bottles,Dict owned){
    NSMutableArray *out=[NSMutableArray array];
    NSMutableSet *clients=NSMutableSet.set;
    for(Dict b in bottles){
        Str prefix=b[@"path"],bid=b[@"id"];if(!prefix.length||!bid.length)continue;
        Str steam=join(prefix,@"drive_c/Program Files (x86)/Steam");
        Str actual=steam.stringByResolvingSymlinksInPath;
        if(has(join(steam,@"steam.exe"))&&![clients containsObject:actual]){
            [clients addObject:actual];
            Str apps=join(steam,@"steamapps"),cache=join(steam,@"appcache");
            NSMutableDictionary *info=[NSMutableDictionary dictionary];
            NSUInteger budget=135000000;
            for(Str shard in names(join(cache,@"appinfo"))){
                if(![shard hasPrefix:@"appinfo_"]||![shard hasSuffix:@".vdf"])continue;
                @autoreleasepool{NSData *d=limited(join(join(cache,@"appinfo"),shard),MIN(budget,16777216));budget-=d.length;metadata(d,info);}
            }
            if(!info.count)metadata(limited(join(cache,@"appinfo.vdf"),budget),info);
            NSMutableOrderedSet *roots=[NSMutableOrderedSet orderedSetWithObject:apps.stringByResolvingSymlinksInPath];
            for(NSArray *kv in pairs(join(apps,@"libraryfolders.vdf")))if([kv[0]isEqual:@"path"]){
                Str base=winPath(prefix,kv[1]);if(base.length)[roots addObject:join(base,@"steamapps")];
            }
            NSMutableSet *installed=[NSMutableSet set];
            for(Str base in roots)for(Str name in names(base)){
                if(![name hasPrefix:@"appmanifest_"]||![name hasSuffix:@".acf"])continue;
                Str manifest=join(base,name);Dict f=fields(manifest);Str aid=f[@"appid"],title=f[@"name"];
                if(!positive(aid,YES)||!title.length||![name isEqual:[NSString stringWithFormat:@"appmanifest_%@.acf",aid]])continue;
                // Skip redistributables and dedicated tools identified by the store.
                Str category=string(info[aid][@"type"]).lowercaseString;
                if([@[@"tool",@"config",@"dlc",@"music",@"video"]containsObject:category]||
                   [string(f[@"installdir"]).lowercaseString isEqual:@"steamworks shared"])continue;
                int state=[f[@"stateflags"]intValue];if(!(state&4)||(state&0x1e0700))continue;
                Str root=child(join(base,@"common"),string(f[@"installdir"]));if(!dir(root))continue;
                Str hint=string(info[aid][@"exe"]);
                Str explicit=string(profileCatalog()[[@"Steam/" stringByAppendingString:aid]][@"exe"]);
                if(explicit.length&&has(child(root,explicit)))hint=explicit;
                Str exe=child(root,hint);if(!has(exe))exe=programs(root).firstObject;
                [out addObject:rowFor(bid,title,exe?:root,@{@"source":@"Steam",@"appID":aid,@"manifest":manifest,@"available":@YES})];
                [installed addObject:aid];
            }
            NSMutableSet *ids=[NSMutableSet set];
            for(NSNumber *n in owned[@"rgOwnedApps"])[ids addObject:n.stringValue];
            NSSet *packages=[NSSet setWithArray:owned[@"rgOwnedPackages"]?:@[]];
            NSData *d=limited(join(cache,@"packageinfo.vdf"),67108864);Reader r={d.bytes,0,d.length};
            uint32_t version=word(&r);word(&r);
            if(version==0x06565528||version==0x06565527)while(r.at+4<=r.end){
                uint32_t pid=word(&r);if(pid==UINT32_MAX)break;r.at+=version==0x06565528?32:24;
                NSMutableSet *add=[NSMutableSet set];kv(&r,nil,add);
                if(pid&&(!owned||[packages containsObject:@(pid)]))[ids unionSet:add];
            }
            for(Str aid in ids){
                if([installed containsObject:aid]||(!owned&&!dir(join(join(cache,@"librarycache"),aid))))continue;
                Dict entry=info[aid];Str title=entry[@"name"],os=string(entry[@"oslist"]).lowercaseString;
                if(!title.length||![@[@"game",@"demo",@"beta",@"mod"]containsObject:string(entry[@"type"]).lowercaseString]||(os.length&&![os containsString:@"windows"]))continue;
                [out addObject:rowFor(bid,title,join(apps,[NSString stringWithFormat:@"appmanifest_%@.acf",aid]),@{@"appID":aid,@"manifest":join(apps,[NSString stringWithFormat:@"appmanifest_%@.acf",aid]),@"available":@NO,@"source":@"Steam"})];
            }
        }
        Str loc=join(prefix,@"drive_c/ProgramData/Epic/EpicGamesLauncher/Data/Manifests");
        for(Str n in names(loc))if([n hasSuffix:@".item"]){
            Str path=join(loc,n);Dict f=decodeData(limited(path,4194304));if(![f isKindOfClass:NSDictionary.class])continue;
            Str aid=string(f[@"AppName"]),ns=string(f[@"CatalogNamespace"]),item=string(f[@"CatalogItemId"]),title=string(f[@"DisplayName"]);
            if(!title.length||!safeToken(aid)||!safeToken(ns)||!safeToken(item)||[f[@"bIsIncompleteInstall"]boolValue]||[ns isEqual:@"ue"]||[aid hasPrefix:@"UE_"])continue;
            if(string(f[@"MainGameAppName"]).length&&![f[@"MainGameAppName"]isEqual:aid])continue;
            if([[f[@"AppCategories"]description].lowercaseString rangeOfString:@"plugins|engines|addons|dlc|applications" options:NSRegularExpressionSearch].length)continue;
            Str exe=child(winPath(prefix,string(f[@"InstallLocation"])),string(f[@"LaunchExecutable"]));
            if(!has(exe)||![exe.pathExtension.lowercaseString isEqual:@"exe"])continue;
            [out addObject:rowFor(bid,title,exe,@{@"source":@"Epic Games",@"appID":aid,@"namespace":ns,@"itemID":item,@"manifest":path,@"available":@YES})];
        }
    }return out;
}
static BOOL scanning;
static NSArray *previousInventory;
static void scanAsync(NSArray *bottles){
    if(scanning)return;scanning=YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{@autoreleasepool{
        NSArray *rows=scan(bottles,nil);dispatch_async(dispatch_get_main_queue(),^{scanning=NO;if(![rows isEqual:previousInventory]){previousInventory=rows;emit(@{@"kind":@"scan",@"items":rows});}});
    }});
}

// Language is a Vela preference. Never modify AppleLanguages or the user's library.
static Str systemLanguageFrom(NSArray *languages){
    for(id value in languages){
        Str idTag = [string(value) stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
        Str language = [idTag componentsSeparatedByString:@"-"].firstObject.lowercaseString;
        if([language isEqual:@"en"] || [language isEqual:@"ru"])return language;
    }
    return @"en";
}
static Str systemLanguage(void){
#ifdef VELA_TEST
    Str list=NSProcessInfo.processInfo.environment[@"VELA_TEST_LANGUAGES"]?:@"ru";
    return systemLanguageFrom([list componentsSeparatedByString:@","]);
#else
    return systemLanguageFrom(NSLocale.preferredLanguages);
#endif
}
static BOOL validLanguageMode(Str value){
    return [value isEqual:@"auto"] || [value isEqual:@"en"] || [value isEqual:@"ru"];
}
static Str languageMode(void){
#ifdef VELA_TEST
    Str value=utf(limited(join(home(),@"Language.txt"),16));
#else
    Str value=[NSUserDefaults.standardUserDefaults stringForKey:@"VelaLanguage"];
#endif
    return validLanguageMode(value)?value:@"auto";
}
static Dict catalog(Str lang){
    Str path=join(join(res(),[lang stringByAppendingString:@".lproj"]),@"Localizable.json");
    id data=decodeData(limited(path,1048576));
    return [data isKindOfClass:NSDictionary.class]?data:@{};
}
static Dict languageSnapshot(Str mode){
    Str lang=[mode isEqual:@"auto"]?systemLanguage():mode;
    NSMutableDictionary *strings=[catalog(@"en") mutableCopy];
    if(![lang isEqual:@"en"])[strings addEntriesFromDictionary:catalog(lang)];
    return @{@"lang":lang,@"strings":[strings copy]};
}
// The report writer and Wine callbacks may read strings on a worker thread.
static Dict activeLanguage;
static os_unfair_lock languageLock=OS_UNFAIR_LOCK_INIT;
static Dict languageData(void){
    static dispatch_once_t once;
    dispatch_once(&once,^{activeLanguage=languageSnapshot(languageMode());});
    os_unfair_lock_lock(&languageLock);
    Dict result=activeLanguage;
    os_unfair_lock_unlock(&languageLock);
    return result;
}
static Str L(Str key){return languageData()[@"strings"][key]?:key;}
static BOOL saveLanguage(Str mode){
    if(!validLanguageMode(mode))return NO;
    languageData();
    Dict next=languageSnapshot(mode);
    if(![next[@"strings"] count])return NO;
#ifdef VELA_TEST
    if(!mkdirp(home())||![bytes(mode)writeToFile:join(home(),@"Language.txt") atomically:YES])return NO;
#else
    [NSUserDefaults.standardUserDefaults setObject:mode forKey:@"VelaLanguage"];
#endif
    os_unfair_lock_lock(&languageLock);
    activeLanguage=next;
    os_unfair_lock_unlock(&languageLock);
    return YES;
}
static Str localizedHTML(Str name){
    Str html=utf(limited(join(res(),name),1048576));
    Dict data=languageData();
    if([name isEqual:@"report.html"]){
        NSMutableDictionary *report=[NSMutableDictionary dictionary];
        Dict labels=data[@"strings"];
        for(Str key in labels){
            if([key hasPrefix:@"report."]||[key isEqual:@"unit.seconds"])report[key]=labels[key];
        }
        data=@{@"lang":data[@"lang"],@"strings":report};
    }
    Str safe=[encode(data) stringByReplacingOccurrencesOfString:@"<" withString:@"\\u003c"];
    return [html stringByReplacingOccurrencesOfString:@"__VELA_LOCALE__" withString:safe];
}

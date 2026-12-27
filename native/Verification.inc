// Does not use the real library, prefixes or application defaults.
#ifdef VELA_TEST
#include "../tests/UpgradeChecks.inc"
#include "../tests/GraphicsChecks.inc"
#endif
static Str verifyPlatform(void){
#ifdef VELA_TEST
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-upgrade"])return verifyUpgrade();
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-graphics"])return checkGraphicsPrefix();
#endif
    if(![systemLanguageFrom(@[@"fr-FR",@"ru-RU",@"en"]) isEqual:@"ru"]||
       ![systemLanguageFrom(@[@"EN_GB",@"ru"]) isEqual:@"en"]||
       ![systemLanguageFrom(@[@"es"]) isEqual:@"en"]||
       ![systemLanguageFrom(@[]) isEqual:@"en"]||validLanguageMode(@"xx"))return @"Language selection";
    Dict en=catalog(@"en"),ru=catalog(@"ru");
    if(![en[@"game.play"] isEqual:@"Play"]||![ru[@"game.play"] isEqual:@"Играть"]||
       ![[NSSet setWithArray:en.allKeys] isEqual:[NSSet setWithArray:ru.allKeys]])return @"Language catalogs";
    for(Str name in @[@"wine/bin/wine",@"wine/bin/wineserver",@"VelaRun.exe",@"VelaSetup.exe",@"window.html",@"report.html"])
        if(!has(join(res(),name)))return [@"Missing " stringByAppendingString:name];
    if(has(join(res(),@"steamcmd.exe"))||VELA_STEAMCMD_ZIP_SHA256.length!=64||VELA_STEAMCMD_SHA256.length!=64)return @"SteamCMD packaging";
    Dict manifest=decodeData(limited(join(res(),@"Compatibility.json"),1048576));
    Dict catalogIndex=parseRecommendations(manifest);
    if(!catalogIndex.count)return @"Bundled profiles";
    if(![catalogIndex isEqual:recommendations()])return @"Profile activation";
    if(!rendererAvailable())return @"Graphics driver integrity";
#ifndef VELA_TEXTURE_LAB
    if(!windowLayerAvailable())return @"Window driver integrity";
#endif
    Dict example=[manifest[@"entries"] firstObject];
    NSMutableDictionary *items=[manifest mutableCopy];
    items[@"entries"]=@[example,example];
    if(parseRecommendations(items))return @"Duplicate profile";
    for(Dict bad in @[@{@"prefix":@"../Test"},@{@"command":@"run"},@{@"card":@"other"},
                      @{@"processors":@YES},@{@"api":@13},@{@"builtin":@[@"a;b"]}]) {
        NSMutableDictionary *test=[example mutableCopy],*opts=[example[@"options"] mutableCopy];
        [opts addEntriesFromDictionary:bad];
        test[@"options"]=opts;items[@"entries"]=@[test];
        if(parseRecommendations(items))return @"Unexpected profile options";
    }
    if(!checkUpdateConfiguration())return @"Update configuration";
    NSURL *candidate=[NSURL URLWithString:@"https://github.com/movpushmov/vela/releases/download/v2.8.1/Vela-2.8.1-macOS-arm64.zip"];
    if(!validRelease(@"2.8.1",@"208.1",candidate)||validRelease(@"2.8.1",@"99",candidate)||
       validRelease(@"2.8.1-beta",@"208.1",candidate)||validRelease(@"2.8.1",@"208.1",[NSURL URLWithString:@"https://example.invalid/other.zip"]))
        return @"Update asset policy";
#ifdef VELA_TEST
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-valve"]){
        NSData *cmd=steamBootstrapAt(join(home(),@"steamcmd.zip"));
        if(!cmd.length||steamBootstrapAt(join(res(),@"window.html")))return @"Valve download check";
        puts("Verified Valve ZIP and bootstrap checksums without launching the client");
    }
#endif
    NSArray *args=@[@"msiexec",@"/i",@"Z:\\Games\\Setup 1.msi",@"INSTALLDIR=Z:\\Games\\Тест 1"];
    if(![panelArgs(@{@"args":args,@"kind":@"installer",@"nativePanels":@YES})
          isEqual:@[join(res(),@"VelaSetup.exe"),@"panels",@"msi",args[1],args[2],args[3]]])return @"MSI panel launcher";
    if(![panelArgs(@{@"args":args,@"kind":@"installer",@"nativePanels":@NO})[1]isEqual:@"folders"])return @"Installer folders only";
    Run *r=Run.new;double now=NSDate.date.timeIntervalSince1970;
    r.samples=[@[@{@"time":@(now-3),@"duration":@1,@"count":@120},@{@"time":@(now),@"duration":@1,@"count":@120}]mutableCopy];
    if([summary(r,60)[@"fps"] doubleValue]!=60)return @"FPS gap";
    Str root=join(NSTemporaryDirectory(),uuid()),journal=join(root,@"temp.json"),lib=join(root,@"d3d11.dll");
    if(![FM()createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nil])return @"tmp";
    @try{
        Str drive=join(root,@"drive_c"),links=join(root,@"dosdevices");
        if(!mkdirp(drive)||!mkdirp(links)||
           ![FM()createSymbolicLinkAtPath:join(links,@"c:") withDestinationPath:@"../drive_c" error:nil]||
           ![FM()createSymbolicLinkAtPath:join(links,@"z:") withDestinationPath:@"/" error:nil])return @"Make fixture drives";
        if(![panelPath(join(drive,@"Тест 1/Test.exe"),root)isEqual:@"C:\\Тест 1\\Test.exe"]||
           ![panelPath(@"/fixture/Тест 1",root)isEqual:@"Z:\\fixture\\Тест 1"]||
           panelPath(@"/fixture/name:bad",root))return @"Panel drive translation";
        Str sub=join(drive,@"Folder Test/Путь 1");
        if(!mkdirp(sub)||!mkdirp(join(sub,@"App.app"))||
           ![bytes(@"data")writeToFile:join(sub,@"app.exe") atomically:YES])return @"Viewer fixture";
        if(![viewerFolder(root,@"C:\\Folder Test\\Путь 1")isEqual:sub.stringByResolvingSymlinksInPath]||
           ![viewerFolder(root,panelPath(sub,root))isEqual:sub.stringByResolvingSymlinksInPath]||
           ![viewerFolder(root,@"C:\\")isEqual:drive.stringByResolvingSymlinksInPath])return @"Viewer folder";
        for(Str unsafe in @[@"c:relative",@"C:\\..\\drive_c",@"C:\\missing",@"file:///fixture",@"\\\\remote\\share",
                            @"C:\\Folder Test\\Путь 1\\app.exe",@"C:\\Folder Test\\Путь 1\\App.app",@"C:\\bad\nname",@"Q:\\"])
            if(viewerFolder(root,unsafe))return @"Invalid viewer request";
        for(Str entry in @[@"steam.exe",@"EpicGamesLauncher.exe",@"VelaRun.exe",@"Test.exe"]){
            NSMutableDictionary *spec=[@{@"kind":@"game",@"nativePanels":@YES,@"prefix":root,
                @"exe":join(drive,@"Games/Test.exe"),@"args":@[entry,@"private game args"]}mutableCopy];
            if(![panelArgs(spec)isEqual:@[join(res(),@"VelaSetup.exe"),@"panels",@"follow",@"C:\\Games\\Test.exe"]])
                return @"Scoped game picker";
            spec[@"nativePanels"]=@NO;
            if(![panelArgs(spec)[1]isEqual:@"folders"])return @"Game folders only";
        }
        Str program=join(root,@"Vela Check.exe");
        if(![bytes(@"fixture")writeToFile:program atomically:YES]||!canStageDXVK(program))return @"Clean DXVK folder";
        if(stageLocal(root,journal,YES).length||![fingerprint(lib)hasSuffix:fixedHash]||!restoreLocal(root,journal)||has(lib)||has(join(root,@"d3d10core.dll")))return @"DXVK restore";
        if(![FM()copyItemAtPath:join(res(),@"OriginalDXVK64.dll") toPath:lib error:nil])return @"copy stock";
        Str before=fingerprint(lib);
        if(![before hasSuffix:stockHash]||stageLocal(root,journal,YES).length||![fingerprint(lib)hasSuffix:fixedHash]||!restoreLocal(root,journal)||![fingerprint(lib)isEqual:before])return @"DXVK stock";
        if(![bytes(@"local mod")writeToFile:lib atomically:YES]||canStageDXVK(program)||!stageLocal(root,journal,YES).length||![utf(limited(lib,32))isEqual:@"local mod"])return @"DXVK mod";
    }@finally{[FM()removeItemAtPath:root error:nil];}
    return @"ok";
}

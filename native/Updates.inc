// Only the production host starts Sparkle. The lab uses a private preference
// and exercises the same release URL and version checks without networking.
static NSString *const VelaFeed=@"https://github.com/movpushmov/vela/releases/latest/download/appcast.xml";
static BOOL checkUpdateConfiguration(void){
    Dict info=NSBundle.mainBundle.infoDictionary;
    NSData *key=[[NSData alloc] initWithBase64EncodedString:string(info[@"SUPublicEDKey"]) options:0];
    return key.length==32&&[VelaFeed isEqual:info[@"SUFeedURL"]]&&
        [info[@"SURequireSignedFeed"]boolValue]&&[info[@"SUVerifyUpdateBeforeExtraction"]boolValue]&&
        ![info[@"SUAllowsKeyRotationBeforeExtraction"]boolValue]&&![info[@"SUAllowsAutomaticUpdates"]boolValue];
}
static BOOL validRelease(Str version,Str build,NSURL *asset){
    if(version.length<5||version.length>8||
       [version rangeOfString:@"^[1-9][0-9]?\\.(0|[1-9][0-9]?)\\.(0|[1-9][0-9]?)$" options:NSRegularExpressionSearch].length!=version.length)return NO;
    NSArray *parts=[version componentsSeparatedByString:@"."];
    Str expected=[NSString stringWithFormat:@"%ld.%@",(long)([parts[0]integerValue]*100+[parts[1]integerValue]),parts[2]];
    Str link=[NSString stringWithFormat:@"https://github.com/movpushmov/vela/releases/download/v%@/Vela-%@-macOS-arm64.zip",version,version];
    return [build isEqual:expected]&&[asset.absoluteString isEqual:link];
}
static Str appVersion(void){return string(NSBundle.mainBundle.infoDictionary[@"CFBundleShortVersionString"]);}

#ifdef VELA_TEST
static BOOL checkAutomatically=YES;
static NSUInteger manualChecks=0;
static void startUpdates(void){}
static BOOL automaticChecks(void){return checkAutomatically;}
static void setAutomaticChecks(BOOL on){checkAutomatically=on;}
static void checkUpdates(void){manualChecks++;}
#else
#import <Sparkle/Sparkle.h>

// A store client can outlive the game which first started it. Include Wine
// processes still running from this bundle even after a Vela relaunch.
static BOOL updateBusy(void){
    if(hasTasks())return YES;
    const int count=proc_listallpids(NULL,0);
    if(count<=0)return NO;
    NSMutableData *buffer=[NSMutableData dataWithLength:(count+128)*sizeof(pid_t)];
    pid_t *pids=buffer.mutableBytes;
    int n=proc_listallpids(pids,(int)buffer.length);
    Str engine=[join(res(),@"wine").stringByResolvingSymlinksInPath stringByAppendingString:@"/"];
    for(int i=0;i<n&&i<count+128;i++){
        char path[PROC_PIDPATHINFO_MAXSIZE]={0};
        if(proc_pidpath(pids[i],path,sizeof(path))>0&&[engine length]&&
           [[NSString stringWithUTF8String:path]hasPrefix:engine])return YES;
    }
    return NO;
}

@interface VelaUpdates : NSObject<SPUUpdaterDelegate>
@property(strong) SPUStandardUpdaterController *controller;
@property(copy) void (^pendingInstall)(void);
@property(assign) BOOL checking,started;
@end
static VelaUpdates *updates;
static void updateMessage(Str text){
    NSAlert *alert=[NSAlert new];alert.messageText=L(@"updates.title");alert.informativeText=text;
    [alert addButtonWithTitle:L(@"common.close")];[alert runModal];
}
static BOOL updatesError(NSError **error,Str message){
    if(error)*error=[NSError errorWithDomain:@"Vela.Updates" code:1 userInfo:@{NSLocalizedDescriptionKey:message}];
    return NO;
}
@implementation VelaUpdates
-(BOOL)updater:(SPUUpdater *)updater mayPerformUpdateCheck:(SPUUpdateCheck)check error:(NSError **)error{
    if(updateBusy())return updatesError(error,L(@"updates.busy"));
    return YES;
}
-(BOOL)updater:(SPUUpdater *)updater shouldProceedWithUpdate:(SUAppcastItem *)item updateCheck:(SPUUpdateCheck)check error:(NSError **)error{
    if(!validRelease(item.displayVersionString,item.versionString,item.fileURL))return updatesError(error,L(@"updates.invalid"));
    if(updateBusy())return updatesError(error,L(@"updates.busy"));
    return YES;
}
-(BOOL)updater:(SPUUpdater *)updater shouldPostponeRelaunchForUpdate:(SUAppcastItem *)item untilInvokingBlock:(void (^)(void))install{
    if(!updateBusy())return NO;
    self.pendingInstall=install;
    notice(L(@"updates.pending"));
    return YES;
}
-(void)request{
    if(!self.started){updateMessage(L(@"updates.invalid"));return;}
    if(updateBusy()){updateMessage(L(@"updates.busy"));return;}
    if(self.pendingInstall){
        void (^install)(void)=self.pendingInstall;
        self.pendingInstall=nil;install();return;
    }
    if(self.checking||!self.controller.updater.canCheckForUpdates)return;
    // A new repository can have no stable release yet. Do not turn GitHub's
    // 404 into a broken-feed error. Sparkle still verifies the entire feed.
    self.checking=YES;
    NSMutableURLRequest *request=[NSMutableURLRequest requestWithURL:[NSURL URLWithString:VelaFeed]
        cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:15];
    request.HTTPMethod=@"HEAD";
    NSURLSession *session=[NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration];
    [[session dataTaskWithRequest:request completionHandler:^(NSData *data,NSURLResponse *response,NSError *error){
        NSInteger status=[response isKindOfClass:NSHTTPURLResponse.class]?((NSHTTPURLResponse *)response).statusCode:0;
        dispatch_async(dispatch_get_main_queue(),^{
            self.checking=NO;
            if(updateBusy())return;
            if(status==404){updateMessage(L(@"updates.unpublished"));return;}
            if(error||status==0){updateMessage(L(@"updates.offline"));return;}
            [self.controller checkForUpdates:nil];
        });
    }] resume];
    [session finishTasksAndInvalidate];
}
@end
static void startUpdates(void){
    updates=[VelaUpdates new];
    if(!checkUpdateConfiguration())return;
    updates.controller=[[SPUStandardUpdaterController alloc]initWithStartingUpdater:NO updaterDelegate:updates userDriverDelegate:nil];
    NSError *error=nil;
    updates.started=[updates.controller.updater startUpdater:&error];
    if(!updates.started)NSLog(@"Vela updater could not start (%ld)",(long)error.code);
}
static BOOL automaticChecks(void){return updates.controller.updater.automaticallyChecksForUpdates;}
static void setAutomaticChecks(BOOL on){
    if(updates.started&&automaticChecks()!=on)updates.controller.updater.automaticallyChecksForUpdates=on;
}
static void checkUpdates(void){[updates request];}
#endif

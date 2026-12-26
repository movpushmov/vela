// Separate data store for account login. No app script handler is installed there.
@interface Login:NSObject<WKNavigationDelegate>
@property(strong) NSWindow *win;
@property(strong) WKWebView *web;
@property(strong) NSArray *bottles;
@end
static Login *account;
@implementation Login
-(void)webView:(WKWebView*)w decidePolicyForNavigationAction:(WKNavigationAction*)act decisionHandler:(void(^)(WKNavigationActionPolicy))decide {
    NSURL *u=act.request.URL;Str h=u.host.lowercaseString;
    BOOL ok=[u.scheme isEqual:@"https"]&&(!u.port||u.port.intValue==443)&&([h hasSuffix:@".steampowered.com"]||[h isEqual:@"steamcommunity.com"]||[h hasSuffix:@".steamcommunity.com"]||[h hasSuffix:@".steamstatic.com"]);
    decide(ok?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
-(void)sync:(id)sender{
    if(![self.web.URL.host isEqual:@"store.steampowered.com"]){[self.web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"https://store.steampowered.com/"]]];return;}
    [self.web callAsyncJavaScript:@"if(location.origin!=='https://store.steampowered.com')return null; const r=await fetch('/dynamicstore/userdata/',{mode:'same-origin',credentials:'same-origin',redirect:'error',cache:'no-store'});const j=await r.json();let clean=x=>Array.isArray(x)?x.filter(n=>Number.isSafeInteger(n)&&n>0&&n<=4294967295).slice(0,125000):[];return {rgOwnedApps:clean(j.rgOwnedApps),rgOwnedPackages:clean(j.rgOwnedPackages)}" arguments:@{} inFrame:nil inContentWorld:WKContentWorld.defaultClientWorld completionHandler:^(id result,NSError *e){
        if(e||![result isKindOfClass:NSDictionary.class]||![result[@"rgOwnedApps"]count]){NSAlert *alert=NSAlert.new;alert.messageText=L(@"steam.signInHint");[alert beginSheetModalForWindow:self.win completionHandler:nil];return;}
        [self.win close];NSArray *inputs=self.bottles;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{NSArray *rows=scan(inputs,result);emit(@{@"kind":@"owned",@"items":rows,@"count":@([result[@"rgOwnedApps"]count])});});
    }];
}
-(void)open:(NSArray*)b{
    self.bottles=b;WKWebViewConfiguration *config=WKWebViewConfiguration.new;config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    self.win=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,950,710) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskResizable|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
    self.win.releasedWhenClosed=NO;self.win.title=L(@"steam.signIn");
    self.web=[[WKWebView alloc]initWithFrame:NSMakeRect(0,52,950,658) configuration:config];self.web.navigationDelegate=self;
    self.web.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;[self.win.contentView addSubview:self.web];
    NSButton *button=[NSButton buttonWithTitle:L(@"steam.sync") target:self action:@selector(sync:)];button.frame=NSMakeRect(20,10,180,33);[self.win.contentView addSubview:button];
    [self.win center];[self.win makeKeyAndOrderFront:nil];[self.web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:[languageData()[@"lang"] isEqual:@"ru"]?@"https://store.steampowered.com/login/?redir=&l=russian":@"https://store.steampowered.com/login/?redir=&l=english"]]];
}
@end
static BOOL trusted(NSURL *u){
    if(![u.scheme isEqual:@"https"]||u.user||u.password||(u.port&&u.port.intValue!=443))return NO;
    for(Str base in @[@"steamcommunity.com",@"steampowered.com",@"steamstatic.com",@"steamusercontent.com",@"epicgames.com",@"gog.com",@"gog-statics.com",@"itunes.apple.com",@"mzstatic.com",@"akamaihd.net"]){
        if([u.host.lowercaseString isEqual:base]||[u.host.lowercaseString hasSuffix:[@"." stringByAppendingString:base]])return YES;
    }return NO;
}
static void saveArt(NSData *data,Str context){
    NSBitmapImageRep *image=data.length<=16777216&&data.length?[NSBitmapImageRep imageRepWithData:data]:nil;
    if(!image||image.pixelsWide>12000||image.pixelsHigh>12000||image.pixelsWide*image.pixelsHigh>54000000){notice(L(@"art.readError"));return;}
    Str key=uuid();NSData *png=[image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    if(!png.length||png.length>16777216||!mkdirp(join(appdir(),@"Artwork"))||![png writeToFile:artPath(key) options:NSDataWritingWithoutOverwriting error:nil]){notice(L(@"art.writeError"));return;}
    emit(@{@"kind":@"artReady",@"v":key,@"context":context});
}
@interface Download:NSObject<NSURLSessionDataDelegate>
@property(copy) NSString *context;
@property(strong) NSMutableData *data;
@property BOOL picture;
@end
@implementation Download
-(void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task willPerformHTTPRedirection:(NSHTTPURLResponse*)res newRequest:(NSURLRequest*)req completionHandler:(void(^)(NSURLRequest*))done{done(trusted(req.URL)?req:nil);}
-(void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)task didReceiveData:(NSData*)d{
    if(self.data.length+d.length>(self.picture?16777216:4000000)){[task cancel];return;}[self.data appendData:d];
}
-(void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)e{
    NSInteger code=[(NSHTTPURLResponse*)task.response statusCode];
    if(e||code<200||code>=300)notice(L(@"art.offline"));
    else if(self.picture)saveArt(self.data,self.context);
    else {
        id object=decodeData(self.data);if(object)emit(@{@"kind":@"catalog",@"v":self.context,@"data":object});else notice(L(@"store.emptyResponse"));
    }
    [s finishTasksAndInvalidate];
}
@end
static Str extras(Str action,Str arg){
    if([action isEqual:@"login"]){account=[Login new];[account open:json(arg)];return @"";}
    if([action isEqual:@"log"]&&safeToken(arg)){Str path=join(join(logs(),arg),@"Wine.log");if(regular(path))[NSWorkspace.sharedWorkspace openURL:url(path)];else notice(L(@"log.wait"));return @"";}
    if([action isEqual:@"later"]){Dict event=json(arg);dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),dispatch_get_main_queue(),^{emit(event);});return @"";}
    if([action isEqual:@"timer"]){[NSTimer scheduledTimerWithTimeInterval:45 repeats:YES block:^(NSTimer*t){emit(@{@"kind":@"tick"});}];return @"";}
    if([action isEqual:@"external"]){
        if([@[@"https://store.steampowered.com/about/",@"https://store.epicgames.com/download"]containsObject:arg])[NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:arg]];
        return @"";
    }
    Dict spec=json(arg);Str ctx=string(spec[@"key"]);
    if([action isEqual:@"picture"]&&[string(spec[@"url"])hasPrefix:@"/"]){saveArt(limited(spec[@"url"],16777216),ctx);return @"";}
    NSURL *u=[NSURL URLWithString:string(spec[@"url"])];if(!trusted(u)){notice(L(@"art.sourceUnavailable"));return @"";}
    Download *d=Download.new;d.context=ctx;d.data=NSMutableData.data;d.picture=[action isEqual:@"picture"];
    NSURLSessionConfiguration *conf=NSURLSessionConfiguration.ephemeralSessionConfiguration;conf.timeoutIntervalForResource=20;conf.HTTPShouldSetCookies=NO;
    NSURLSession *s=[NSURLSession sessionWithConfiguration:conf delegate:d delegateQueue:nil];[[s dataTaskWithURL:u]resume];return @"";
}

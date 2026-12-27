// macOS adapters. All application decisions and views are supplied by the Teyra process.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <Carbon/Carbon.h>
#import <CommonCrypto/CommonDigest.h>
#import <libproc.h>
#import <sys/file.h>
#import <sys/stat.h>
#import <util.h>
#import <os/lock.h>
#import <math.h>
typedef NSString *Str;
typedef NSDictionary *Dict;
static NSFileManager *FM(void){return [NSFileManager defaultManager];}
#ifdef VELA_TEXTURE_LAB
static BOOL previewRequested(void) {
    NSArray *args=NSProcessInfo.processInfo.arguments;
    return args.count==2 && [args.lastObject isEqual:@"--preview-lab"];
}
#else
static BOOL previewRequested(void) {return NO;}
#endif
static Str home(void){
#ifdef VELA_TEXTURE_LAB
    return [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"Test Data"];
#elif defined(VELA_TEST)
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-graphics"]){
        static Str root;
        static dispatch_once_t once;
        dispatch_once(&once,^{
            root=[NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:
                  [@"Graphics-" stringByAppendingString:NSUUID.UUID.UUIDString]];
        });
        return root;
    }
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-locale"])return [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"LocaleLab"];
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-panels"]||[NSProcessInfo.processInfo.arguments containsObject:@"--check-install"])return [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"InstallerLab"];
    if([NSProcessInfo.processInfo.arguments containsObject:@"--auto-lab"]&&[NSProcessInfo.processInfo.arguments containsObject:@"--check-runtime"])return [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"AutoLab"];
    Str name=[NSProcessInfo.processInfo.arguments containsObject:@"--check-runtime"]?@"DeviceLab":([NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"]?@"Preview":@"Lab");
    return [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:name];
#else
    return NSHomeDirectory();
#endif
}
static Str appdir(void){return [home() stringByAppendingPathComponent:@"Library/Application Support/Vela"];}
static Str res(void){return NSBundle.mainBundle.resourcePath;}
static Str join(Str p,Str name){return [p stringByAppendingPathComponent:name];}
static Str logs(void){return join(home(),@"Library/Logs/Vela");}
static BOOL has(Str p){return p.length && [FM() fileExistsAtPath:p];}
static BOOL dir(Str p){BOOL d=NO;return [FM() fileExistsAtPath:p isDirectory:&d]&&d;}
static BOOL mkdirp(Str p){return [FM() createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:nil];}
static NSURL *url(Str path){return [NSURL fileURLWithPath:path];}
static Str uuid(void){return NSUUID.UUID.UUIDString;}
static Str string(id o){return [o isKindOfClass:NSString.class]?o:@"";}
static Str L(Str key);
static Str errorText(NSError *e){return e.localizedDescription?:L(@"error.system");}
static NSData *bytes(Str s){return [s dataUsingEncoding:NSUTF8StringEncoding];}
static Str utf(NSData *d){return d?([[NSString alloc]initWithData:d encoding:NSUTF8StringEncoding]?:@""):@"";}
static id decodeData(NSData *d){return d?[NSJSONSerialization JSONObjectWithData:d options:0 error:nil]:nil;}
static id json(Str t){return decodeData(bytes(t));}
static Str encode(id value){return value?utf([NSJSONSerialization dataWithJSONObject:value options:0 error:nil]):@"";}
static NSData *limited(Str p,NSUInteger max){NSDictionary *a=[FM() attributesOfItemAtPath:p error:nil];if(![a.fileType isEqual:NSFileTypeRegular]||a.fileSize>max)return nil;return [NSData dataWithContentsOfFile:p options:NSDataReadingMappedIfSafe error:nil];}
#include "Locale.inc"
static Str sha(NSData *d){if(!d)return @"";unsigned char hash[32];CC_SHA256(d.bytes,(CC_LONG)d.length,hash);NSMutableString *s=[NSMutableString string];for(int i=0;i<32;i++)[s appendFormat:@"%02x",hash[i]];return s;}
static BOOL safeToken(Str s){return s.length>0&&s.length<200&&[s rangeOfString:@"^[A-Za-z0-9][A-Za-z0-9_.-]*$" options:NSRegularExpressionSearch].location==0;}
static BOOL positive(Str s,BOOL small){if(!s.length||s.length>20)return NO;errno=0;char *end=NULL;uint64_t v=strtoull(s.UTF8String,&end,10);return errno==0&&v>0&&(!small||v<=UINT32_MAX)&&!*end&&[s isEqual:@(v).stringValue];}
static Str viewerID(void){
    Str ident=string([NSUserDefaults.standardUserDefaults objectForKey:@"NSFileViewer"]);
    if(ident.length&&[NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:ident])return ident;
    NSURL *viewer=[NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:url(home())];
    return viewer?[NSBundle bundleWithURL:viewer].bundleIdentifier?:@"com.apple.finder":@"com.apple.finder";
}
static Str viewerTitle(void){
    NSURL *app=[NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:viewerID()];
    return app?[FM()displayNameAtPath:app.path].stringByDeletingPathExtension:@"Finder";
}
static UTType *exeType(void){return [UTType typeWithFilenameExtension:@"exe"];}
static BOOL isDefault(void){
    NSURL *current=[NSWorkspace.sharedWorkspace URLForApplicationToOpenContentType:exeType()];
    return current && [current.URLByResolvingSymlinksInPath.path isEqual:NSBundle.mainBundle.bundleURL.URLByResolvingSymlinksInPath.path];
}
static int (*receiveEvent)(const char *);
static BOOL ready=NO,started=NO;
static NSMutableArray *queue;
static void emit(Dict event){
    dispatch_async(dispatch_get_main_queue(),^{
#ifdef VELA_TEST
        if([NSProcessInfo.processInfo.arguments containsObject:@"--check-panels"]&&[event[@"kind"]isEqual:@"ended"]){
            fprintf(stderr,"Panel lab finished: %s\n",string(event[@"message"]).UTF8String);
            exit(string(event[@"message"]).length?80:0);
        }
#endif
        if(!ready){[queue addObject:event];return;}
        receiveEvent(encode(event).UTF8String);
#ifdef VELA_TEST
        if([NSProcessInfo.processInfo.arguments containsObject:@"--check-runtime"]){
            fprintf(stderr,"%s: %s\n",string(event[@"kind"]).UTF8String,string(event[@"message"]?:event[@"v"]).UTF8String);
            if([NSProcessInfo.processInfo.arguments containsObject:@"--check-companions"] && [event[@"kind"]isEqual:@"attached"]){
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC),dispatch_get_main_queue(),^{
                    emit(@{@"kind":@"companions"});
                    emit(@{@"kind":@"companionRun",@"v":@"manual"});
                    emit(@{@"kind":@"companionRun",@"v":@"manual"});
                });
            }
            if([event[@"kind"]isEqual:@"ended"])exit(string(event[@"message"]).length?51:0);
        }
#endif
    });
}
static void notice(Str s){emit(@{@"kind":@"notice",@"v":s?:@""});}
static void openViewerFolder(Str folder,void (^completion)(BOOL,NSError *)){
    NSWorkspace *workspace=NSWorkspace.sharedWorkspace;
    NSURL *viewer=[workspace URLForApplicationWithBundleIdentifier:viewerID()];
    if(!viewer||!dir(folder)){completion(NO,nil);return;}
    [workspace openURLs:@[url(folder)] withApplicationAtURL:viewer configuration:NSWorkspaceOpenConfiguration.configuration
       completionHandler:^(NSRunningApplication *app,NSError *error){
        dispatch_async(dispatch_get_main_queue(),^{completion(app!=nil&&!error,error);});
    }];
}
static void reveal(Str p){
    if(!has(p)){notice(L(@"error.pathGone"));return;}
    BOOL folder=dir(p);
    if(!folder&&[viewerID()isEqual:@"com.apple.finder"]){
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[url(p)]];return;
    }
    openViewerFolder(folder?p:p.stringByDeletingLastPathComponent,^(BOOL ok,NSError *error){
        if(!ok)notice(error?[L(@"error.openFolderDetails") stringByAppendingString:errorText(error)]:L(@"error.openFolder"));
    });
}
static void claimExe(void){
    [NSWorkspace.sharedWorkspace setDefaultApplicationAtURL:NSBundle.mainBundle.bundleURL toOpenContentType:exeType() completionHandler:^(NSError *err){
        emit(@{@"kind":@"claimed",@"v":err?errorText(err):@""});
    }];
}
static WKWebView *page,*overlayPage;
static NSWindow *window;
static NSPanel *panel,*fpsPanel;
static NSTextField *fpsText;
static BOOL overlayReady,overlayVisible;
static Str pendingPanel;
static void draw(Str target,Str html){
    WKWebView *view=page;
    if([target isEqual:@"panel"]){view=overlayPage;pendingPanel=html;if(!overlayReady)return;}
    [view callAsyncJavaScript:@"draw(area,html)" arguments:@{@"area":target,@"html":html?:@""} inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];
}
// Render macOS symbols at the system weight. Only the alpha channel is
// used by the web view, so icons inherit hover and selection colors.
static Str glyph(Str name){
    if(!NSApp)return @""; // Headless --audit has no connection to WindowServer.
    static NSMutableDictionary *cache;
    if(!cache)cache=NSMutableDictionary.new;
    if(!safeToken(name))return @"";
    if(cache[name])return cache[name];
    NSImage *image=[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
    if(!image)image=[NSImage imageWithSystemSymbolName:@"circle" accessibilityDescription:nil];
    image=[image imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:34 weight:NSFontWeightMedium]];
    NSBitmapImageRep *rep=[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation];
    NSData *data=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    if(!data)return @"";
    Str result=[@"data:image/png;base64," stringByAppendingString:[data base64EncodedStringWithOptions:0]];
    cache[name]=result;return result;
}
#include "LibraryArt.inc"
static Str artPath(Str key){return safeToken(key)?join(join(appdir(),@"Artwork"),[key stringByAppendingString:@".image"]):@"";}
static void opened(NSArray<NSURL*> *urls){
    NSMutableArray *items=[NSMutableArray array];
    for(NSURL *u in urls)if(u.fileURL&&[@[@"exe",@"msi"]containsObject:u.pathExtension.lowercaseString])[items addObject:u.URLByStandardizingPath.path];
    if(items.count){[NSApp activate];[window makeKeyAndOrderFront:nil];emit(@{@"kind":@"files",@"paths":items});}
}
@interface VelaView:WKWebView @end
@implementation VelaView
-(void)mouseDown:(NSEvent*)event{
    NSPoint here=[self convertPoint:event.locationInWindow fromView:nil];
    CGFloat y=self.isFlipped?here.y:self.bounds.size.height-here.y;
    if(self==page&&self.window&&y>=0&&y<18){
        if(event.clickCount==2)[self.window performZoom:nil];else [self.window performWindowDragWithEvent:event];
        return;
    }
    [super mouseDown:event];
}
-(NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender{return [sender.draggingPasteboard.types containsObject:NSPasteboardTypeFileURL]?NSDragOperationCopy:NSDragOperationNone;}
-(NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender{return [self draggingEntered:sender];}
-(BOOL)performDragOperation:(id<NSDraggingInfo>)sender{
    opened([sender.draggingPasteboard readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}]);return YES;
}
@end
static void closeHUD(void);
static void disconnectStoreViewers(void);
static BOOL hasTasks(void);
#include "Updates.inc"
@interface VelaHost:NSObject<NSApplicationDelegate,WKScriptMessageHandler,WKURLSchemeHandler,WKNavigationDelegate>
-(void)installMenu;
@end
static VelaHost *delegate;
static WKWebView *web(BOOL popup){
    WKWebViewConfiguration *c=[WKWebViewConfiguration new];
    c.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    [c.userContentController addScriptMessageHandler:delegate name:@"vela"];
    [c setURLSchemeHandler:delegate forURLScheme:@"vela"];
    WKWebView *view=[[VelaView alloc]initWithFrame:NSMakeRect(0,0,popup?390:1140,popup?288:760) configuration:c];
    view.navigationDelegate=delegate;
    [view registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
    [view loadHTMLString:localizedHTML(@"window.html") baseURL:nil];
    return view;
}
static NSMenu *menu(NSMenu *root,Str name){
    NSMenuItem *item=[root addItemWithTitle:name action:nil keyEquivalent:@""];
    item.submenu=[[NSMenu alloc]initWithTitle:name];return item.submenu;
}
static void action(NSMenu *m,Str title,Str event,Str key){
    NSMenuItem *item=[m addItemWithTitle:title action:@selector(menuAction:) keyEquivalent:key];
    item.target=delegate;item.representedObject=event;
}
#ifdef VELA_TEST
static void checkProgramPanel(void);
static void checkPresentedPanel(NSSavePanel *panel);
static BOOL viewTests(void){return [NSProcessInfo.processInfo.arguments containsObject:@"--check-install"]||[NSProcessInfo.processInfo.arguments containsObject:@"--check-views"]||[NSProcessInfo.processInfo.arguments containsObject:@"--check-runtime"]||[NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"];}
#include "../tests/InstallerChecks.inc"
#include "../tests/WindowChecks.inc"
#endif
@implementation VelaHost
-(void)webView:(WKWebView*)w decidePolicyForNavigationAction:(WKNavigationAction*)act decisionHandler:(void(^)(WKNavigationActionPolicy))decide{
    decide([act.request.URL.absoluteString isEqual:@"about:blank"]?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
-(void)webView:(WKWebView*)w startURLSchemeTask:(id<WKURLSchemeTask>)task{
    NSURL *u=task.request.URL;
    NSData *d=[u.host isEqual:@"art"]?limited(artPath(u.lastPathComponent),16777216):nil;
    if([u.host isEqual:@"steam"]&&steamImages[u.lastPathComponent])d=limited(steamImages[u.lastPathComponent],16777216);
    if(!d.length){[task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorFileDoesNotExist userInfo:nil]];return;}
    const uint8_t *b=d.bytes;Str mime=d.length&&b[0]==0x89?@"image/png":@"image/jpeg";
    [task didReceiveResponse:[[NSURLResponse alloc]initWithURL:u MIMEType:mime expectedContentLength:d.length textEncodingName:nil]];
    [task didReceiveData:d];[task didFinish];
}
-(void)webView:(WKWebView*)w stopURLSchemeTask:(id<WKURLSchemeTask>)task{}
-(void)userContentController:(WKUserContentController*)controller didReceiveScriptMessage:(WKScriptMessage*)msg{
    if(!msg.frameInfo.mainFrame || ![msg.body isKindOfClass:NSDictionary.class])return;
    Dict event=msg.body;Str k=string(event[@"kind"]);
    if(msg.webView==overlayPage){
        if([k isEqual:@"ready"]){overlayReady=YES;if(pendingPanel)draw(@"panel",pendingPanel);return;}
        if(![k hasPrefix:@"hud"])return;
    }else if(msg.webView!=page)return;
    if([k isEqual:@"ready"]){
        if(ready)return;ready=YES;emit(started?@{@"kind":@"reloaded"}:event);started=YES;for(Dict d in queue)emit(d);[queue removeAllObjects];return;
    }
    emit(event);
}
-(void)application:(NSApplication*)a openURLs:(NSArray<NSURL*>*)urls{opened(urls);}
-(void)application:(NSApplication*)a openFiles:(NSArray<NSString*>*)paths{
    NSMutableArray *urls=[NSMutableArray array];for(Str p in paths)[urls addObject:url(p)];opened(urls);
    [a replyToOpenOrPrint:NSApplicationDelegateReplySuccess];
}
-(BOOL)applicationShouldHandleReopen:(NSApplication*)a hasVisibleWindows:(BOOL)b{[window makeKeyAndOrderFront:nil];return YES;}
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)a{return !hasTasks();}
-(NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)a{
    if(!hasTasks())return NSTerminateNow;
#ifdef VELA_TEXTURE_LAB
    if(previewRequested())return NSTerminateCancel;
#endif
    NSAlert *s=[NSAlert new];s.messageText=L(@"quit.busy");s.informativeText=L(@"quit.message");
    [s addButtonWithTitle:L(@"quit.background")];[s addButtonWithTitle:L(@"common.cancel")];if([s runModal]==NSAlertFirstButtonReturn)[window orderOut:nil];return NSTerminateCancel;
}
-(void)applicationWillTerminate:(NSNotification*)n{disconnectStoreViewers();closeHUD();}
-(void)applicationDidBecomeActive:(NSNotification*)n{if(ready)emit(@{@"kind":@"activated"});}
-(void)webViewWebContentProcessDidTerminate:(WKWebView *)view{
    if(view==overlayPage)overlayReady=NO;
    if(view==page)ready=NO;
    [view loadHTMLString:localizedHTML(@"window.html") baseURL:nil];
}
-(void)showSteamLobby:(NSPasteboard*)pb userData:(NSString*)data error:(NSString**)err{
    [window makeKeyAndOrderFront:nil];emit(@{@"kind":@"lobby",@"v":[pb stringForType:NSPasteboardTypeString]?:@""});
}
-(void)menuAction:(NSMenuItem*)item{emit(@{@"kind":item.representedObject});}
-(void)installMenu{
    NSMenu *main=[NSMenu new],*a=menu(main,@"Vela"),*g=menu(main,L(@"menu.programs")),*edit=menu(main,L(@"menu.edit"));
    [a addItemWithTitle:L(@"menu.about") action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
#ifndef VELA_TEXTURE_LAB
    action(a,L(@"updates.check"),@"checkUpdates",@"");
    action(a,L(@"menu.associate"),@"association",@"");
#endif
    action(a,L(@"app.menu"),@"preferences",@",");
    action(a,L(@"menu.advanced"),@"settings",@"");
    [a addItemWithTitle:L(@"menu.hide") action:@selector(hide:) keyEquivalent:@"h"];
    [a addItemWithTitle:L(@"menu.quit") action:@selector(terminate:) keyEquivalent:@"q"];
    action(g,L(@"menu.add"),@"choose",@"o");action(g,L(@"common.installer"),@"installer",@"I");action(g,L(@"common.run"),@"play",@"r");action(g,L(@"menu.lobby"),@"lobby",@"l");action(g,L(@"menu.refresh"),@"sync",@"u");action(g,L(@"menu.overlay"),@"overlay",@"P");action(g,L(@"menu.stores"),@"stores",@"M");
    [edit addItemWithTitle:L(@"menu.undo") action:@selector(undo:) keyEquivalent:@"z"];
    [edit addItemWithTitle:L(@"menu.cut") action:@selector(cut:) keyEquivalent:@"x"];
    [edit addItemWithTitle:L(@"common.copy") action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:L(@"menu.paste") action:@selector(paste:) keyEquivalent:@"v"];
    [edit addItemWithTitle:L(@"menu.selectAll") action:@selector(selectAll:) keyEquivalent:@"a"];action(edit,L(@"menu.find"),@"find",@"f");
    NSMenu *win=menu(main,L(@"menu.window"));[win addItemWithTitle:L(@"common.close") action:@selector(performClose:) keyEquivalent:@"w"];[win addItemWithTitle:L(@"menu.minimize") action:@selector(performMiniaturize:) keyEquivalent:@"m"];NSApp.windowsMenu=win;
    NSApp.mainMenu=main;
#ifndef VELA_TEST
    NSApp.servicesProvider=self;
#endif
}
-(void)applicationDidFinishLaunching:(NSNotification*)n{
#ifdef VELA_TEST
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-panels"]){checkProgramPanel();return;}
    if(viewTests()){checkViews();return;}
#endif
    [self installMenu];
#ifndef VELA_TEXTURE_LAB
    startUpdates();
#endif
    window=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,1140,760) styleMask:NSWindowStyleMaskFullSizeContentView|NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    window.title=@"Vela";window.titleVisibility=NSWindowTitleHidden;window.titlebarAppearsTransparent=YES;
    window.titlebarSeparatorStyle=NSTitlebarSeparatorStyleNone;window.backgroundColor=[NSColor colorWithSRGBRed:17./255 green:18./255 blue:21./255 alpha:1];
    window.releasedWhenClosed=NO;window.minSize=NSMakeSize(995,705);window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];page=web(NO);window.contentView=page;[window center];[window setFrameAutosaveName:@"VelaLibraryWindowFull"];
#ifdef VELA_TEXTURE_LAB
    if (previewRequested()) { [window orderBack:nil]; return; }
#endif
    [window makeKeyAndOrderFront:nil];[NSApp activate];
}
@end
int VelaLoop(int(*callback)(const char*)){
    @autoreleasepool{receiveEvent=callback;queue=[NSMutableArray array];[NSApplication sharedApplication];delegate=[VelaHost new];NSApp.delegate=delegate;NSApplicationActivationPolicy policy=NSApplicationActivationPolicyRegular;
#ifdef VELA_TEST
    if(viewTests())policy=NSApplicationActivationPolicyProhibited;
#endif
    [NSApp setActivationPolicy:policy];[NSApp run];}
    return 0;
}
#include "Profiles.inc"
#include "Files.inc"
#include "Automatic.inc"
#include "Inventory.inc"
#include "Installer.inc"
#include "TextureLab.inc"
#include "Session.inc"
#include "Extras.inc"
#include "Verification.inc"
#ifdef VELA_TEST
#include "../tests/TraceChecks.inc"
#include "../tests/PanelChecks.inc"
#endif
static Str runOp(Str op,Str a,Str b){
#define OP(name) if([op isEqual:@name])
    OP("text")return L(a);
    OP("language")return languageData()[@"lang"];
    OP("systemLanguage")return systemLanguage();
    OP("languageMode")return languageMode();
    OP("appVersion")return appVersion();
    OP("autoUpdates")return automaticChecks()?@"1":@"0";
    OP("setUpdates"){setAutomaticChecks([a isEqual:@"1"]);return @"";}
    OP("checkUpdates"){dispatch_async(dispatch_get_main_queue(),^{checkUpdates();});return @"";}
    OP("lastBackup"){
        Str path=[NSUserDefaults.standardUserDefaults stringForKey:@"VelaLastBackup"];
        return path.isAbsolutePath&&dir(path)?path:@"";
    }
    OP("setLanguage"){
        if(!saveLanguage(a))return @"0";
        [delegate installMenu];
        Str data=encode(languageData());
        draw(@"locale",data);
        if(overlayPage){
            [overlayPage callAsyncJavaScript:@"draw('locale',data)" arguments:@{@"data":data} inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];
            if(overlayVisible&&front)emit(@{@"kind":@"hudOpen",@"v":front.key,@"recording":@(front.recording!=nil),@"shortcut":shortcut});
        }
        return @"1";
    }
    OP("verify")return verifyPlatform();
    OP("testHost"){
#if defined(VELA_TEST) || defined(VELA_TEXTURE_LAB)
        return @"1";
#else
        return @"0";
#endif
    }
    OP("root")return appdir();
    OP("home")return home();
    OP("username")return NSUserName();
    OP("resources")return res();
    OP("uuid")return uuid();
    OP("viewer")return viewerTitle();
    OP("steamIcon")return steamImageKey(a,b,YES);
    OP("steamCover")return steamImageKey(a,b,NO);
    OP("glyph")return glyph(a);
    OP("chart")return chartData(a);
    OP("activateExternal"){
        if(!a.isAbsolutePath||![a.pathExtension.lowercaseString isEqual:@"exe"])return @"0";
        Dict match=processes()[a.lastPathComponent.lowercaseString];
        if(![match[@"path"]isEqual:a])return @"0";
        return [[NSRunningApplication runningApplicationWithProcessIdentifier:[match[@"pid"]intValue]] activateWithOptions:0]?@"1":@"0";
    }
    OP("default"){
#ifdef VELA_TEXTURE_LAB
        return @"1";
#elif defined(VELA_TEST)
        return [NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"]?@"1":@"0";
#else
        return isDefault()?@"1":@"0";
#endif
    }
#ifdef VELA_TEXTURE_LAB
    OP("associate")return @"";
    OP("offer")return @"0";
#else
    OP("associate"){claimExe();return @"";}
    OP("offer"){
#ifdef VELA_TEST
        return @"1";
#endif
        NSUserDefaults *u=NSUserDefaults.standardUserDefaults;
        if([u boolForKey:@"DidOfferExeV2"]||isDefault())return @"0";
        [u setBool:YES forKey:@"DidOfferExeV2"];return @"1";
    }
#endif
    OP("reveal"){reveal(a);return @"";}
    OP("exists")return has(a)?@"1":@"0";
    OP("u32")return positive(a,YES)?@"1":@"0";
    OP("u64")return positive(a,NO)?@"1":@"0";
    OP("profiles")return encode(profileCatalog());
    OP("recommendations")return encode(recommendations());
#ifdef VELA_TEXTURE_LAB
    OP("textureLab")return @"1";
#else
    OP("textureLab")return @"0";
#endif
    OP("graphicsLayer")return rendererAvailable()?@"1":@"0";
    OP("textureStatus")return textureStatus();
    OP("downloadTextureModel"){downloadTextureModel();return @"";}
    OP("textureLive"){
        Run *s=jobs[a];
        return s && !s.finished && s.spec[@"env"][@"VELA_TEXTURE_DIR"] &&
            !s.spec[@"env"][@"VELA_TEXTURE_FRAMES_ONLY"]?@"1":@"0";
    }
    OP("windowLayer")return windowLayerAvailable()?@"1":@"0";
    OP("labPreview")return previewRequested()?@"1":@"0";
    OP("spatialAvailable")return spatialAvailable()?@"1":@"0";
    OP("textureReady")return textureReady()?@"1":@"0";
    OP("frameComparison")return compareMode(jobs[a]);
    OP("frameToggle")return compareFrames(jobs[a])?@"1":@"0";
    OP("frameSet")return liveFrameMode(jobs[a],b)?@"1":@"0";
    OP("textureMode")return textureMode(a)?@"1":@"0";
    OP("textureSet")return setTextureMode(a,[b isEqual:@"1"])?@"1":@"0";
    OP("textureStats")return textureStats(a,jobs[a].started);
    OP("completeCopy")return completeCopy(a,json(b))?@"1":@"0";
    OP("desktop")return encode(currentDesktop());
    OP("canStage")return canStageDXVK(a)?@"1":@"0";
    OP("sameFile")return a.isAbsolutePath&&b.isAbsolutePath&&has(a)&&has(b)&&[a.stringByResolvingSymlinksInPath isEqual:b.stringByResolvingSymlinksInPath]?@"1":@"0";
    OP("inspect")return encode(inspect(a));
    OP("load"){librarySnapshot=limited(readPath(),16000000);return utf(librarySnapshot);}
    OP("save")return saveLibrary(a)?@"1":@"0";
    OP("draw"){draw(a,b);return @"";}
    OP("pick"){pickFile(a,b);return @"";}
    OP("scan"){if([b isEqual:@"force"])previousInventory=nil;scanAsync(json(a));return @"";}
    OP("inventory")return encode(scan(json(a),nil));
    OP("launch")return launch(json(a));
    OP("companionStamp")return companionStamp(a,b);
    OP("companionRun")return startCompanion(jobs[a],json(b),NO);
    OP("copySetupFolder")return copySetupFolder(a);
    OP("installIO")return installerIO(a,b);
    OP("logs")return logs();
    OP("urlencode")return [a stringByAddingPercentEncodingWithAllowedCharacters:NSCharacterSet.alphanumericCharacterSet];
    OP("prefs")return [NSUserDefaults.standardUserDefaults stringForKey:[@"Vela2." stringByAppendingString:a]]?:@"";
    OP("setPref"){[NSUserDefaults.standardUserDefaults setObject:b forKey:[@"Vela2." stringByAppendingString:a]];return @"";}
    OP("focus"){[NSApp activate];[window makeKeyAndOrderFront:nil];return @"";}
    OP("args")return encode(NSProcessInfo.processInfo.arguments);
    OP("timeout"){[NSThread sleepForTimeInterval:0.1];return @"";}
    OP("runtime")return sessionOp(a,b);
    OP("extra")return extras(a,b);
    return @"";
}
const char *VelaInvoke(const char *op,const char *a,const char *b){
    static NSData *reply;
    @autoreleasepool {
        @try{Str out=runOp(@(op),@(a),@(b))?:@"";reply=[NSData dataWithBytes:out.UTF8String length:strlen(out.UTF8String)+1];}@catch(NSException *e){NSLog(@"Vela operation %s failed: %@",op,e.name);reply=[NSData dataWithBytes:"" length:1];}
        return reply.bytes;
    }
}

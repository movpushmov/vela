// A background rendering test for our own WKWebView. No user events or GUI automation.
// A ready message only means the bridge is installed. The first main
// and sheet (or HUD) writes still cross two asynchronous queues. Poll a
// read-only predicate, then run the assertion and any clicks exactly once.
static void awaitFixture(BOOL hud,NSTimeInterval deadline,dispatch_block_t next){
    WKWebView *view=hud?overlayPage:page;
    if(NSProcessInfo.processInfo.systemUptime>=deadline){
        fprintf(stderr,"Timed out waiting for the first %s render (bridge %d)\n",
                hud?"overlay":"library",hud?overlayReady:ready);
        exit(25);
    }
    dispatch_block_t retry=^{
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            awaitFixture(hud,deadline,next);
        });
    };
    if(!view || !(hud?overlayReady:ready)){retry();return;}
    Str probe=hud?@"!!document.querySelector('#main [data-act=hudRecord]')":
        @"!!document.querySelector('#main aside') && !!document.querySelector('#sheet .modal')";
    [view evaluateJavaScript:probe completionHandler:^(id value,NSError *error){
        if(error){fprintf(stderr,"WebKit readiness failed: %s\n",error.description.UTF8String);exit(34);}
        if([value boolValue])next();else retry();
    }];
}
static void afterFirstRender(BOOL hud,dispatch_block_t next){
    awaitFixture(hud,NSProcessInfo.processInfo.systemUptime+8,next);
}
#include "LibraryChecks.inc"
static void testTracePipeline(void);
#include "LocaleChecks.inc"
static void checkStep(int n);
static void renderDone(int n){
    if(n==0||n==5){afterFirstRender(n==5,^{checkStep(n);});return;}
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,180*NSEC_PER_MSEC),dispatch_get_main_queue(),^{checkStep(n);});
}
static void checkStep(int n){
    WKWebView *webview=n==5?overlayPage:page;
    [webview evaluateJavaScript:@"document.body.innerText + (document.querySelector('#sheet [name=nativePanels]')?.checked ? ' [on]' : ' [off]')" completionHandler:^(id value,NSError *error){
        Str s=string(value);NSArray *expected=@[([NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"]?L(@"associate.title"):@"Назначить Vela"),([NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"]?L(@"library.title").uppercaseString:@"Открывать .exe в Vela"),@"Расширенные настройки",@"Играть",@"Запустить программу с сохранёнными настройками",@"Записать отчёт",@"Играть",@"[off]",@"Играть",@"[on]"];
        if(error||![s containsString:expected[n]]){fprintf(stderr,"state %d missing %s: %s %s\n",n,[expected[n]UTF8String],s.UTF8String,error.description.UTF8String);exit(34);}
        printf("Passed view %d: %s\n",n,[expected[n]UTF8String]);fflush(stdout);
        [webview takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *snap,NSError *err){
            if(snap){NSData *data=[[NSBitmapImageRep imageRepWithData:snap.TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                [data writeToFile:join(home(),[NSString stringWithFormat:@"view-%d.png",n]) atomically:YES];}
            if(n==1&&[NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"])exit(0);
            switch(n){
                case 0: if(![NSProcessInfo.processInfo.arguments containsObject:@"--preview-library"])testTracePipeline();emit(@{@"kind":@"close"});break;
                case 1: emit(@{@"kind":@"settings"});break;
                case 2:
                    if(![s containsString:@"Диалоги macOS"]||![s containsString:@"[on]"])exit(36);
                    emit(@{@"kind":@"save",@"data":@{@"name":@"Vela Frames",@"fps":@"120",@"nativePanels":@NO}});break;
                case 3: emit(@{@"kind":@"files",@"paths":@[join(home(),@"Vela Frames.exe")]});break;
                case 4: emit(@{@"kind":@"close"});overlayPage=web(YES);overlayVisible=YES;emit(@{@"kind":@"hudOpen",@"v":@"frames",@"shortcut":@"⌃⇧V"});break;
                case 5: emit(@{@"kind":@"save",@"data":@{@"name":@"Vela Frames",@"fps":@"Без лимита"}});break;
                case 6: case 8: emit(@{@"kind":@"settings"});break;
                case 7:
                    if(![s containsString:@"Диалоги macOS"])exit(37);
                    emit(@{@"kind":@"reset"});break;
                case 9:emit(@{@"kind":@"close"});
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,180*NSEC_PER_MSEC),dispatch_get_main_queue(),^{libraryCheck(0);});return;
                default:exit(0);
            }
            renderDone(n+1);
        }];
    }];
}
// Click Play in the private WebKit library, only for the device and frame fixtures.
static void playDevice(int stage) {
    if(!ready){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,100*NSEC_PER_MSEC),dispatch_get_main_queue(),^{playDevice(stage);});return;
    }
    Str js=stage==0?@"document.querySelector('.modal .close')?.click()":
        stage==1?@"document.querySelector('.tile[data-v=devicetest]').click()":
        @"(()=>{const b=find('.play');if(find('.modal')||b.dataset.act!=='play'||b.dataset.v!=='devicetest'||b.textContent!=='Играть')throw Error('wrong play action');b.click()})()";
    if(stage==2&&[NSProcessInfo.processInfo.arguments containsObject:@"--check-mode"]){
        js=@"find('[data-act=modes]').click()";
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            [page evaluateJavaScript:@"find('[data-act=playMode]').click()" completionHandler:^(id value,NSError *e){if(e)exit(53);}];
        });
    }
    [page evaluateJavaScript:js completionHandler:^(id result,NSError *err){
        if(err){fprintf(stderr,"Play test %d: %s\n",stage,err.description.UTF8String);exit(52);}
        if(stage<2)dispatch_after(dispatch_time(DISPATCH_TIME_NOW,170*NSEC_PER_MSEC),dispatch_get_main_queue(),^{playDevice(stage+1);});
    }];
}
static void checkViews(void){
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-locale"]){
        [delegate installMenu];page=web(NO);[page setFrameSize:NSMakeSize(995,705)];
        afterFirstRender(NO,^{localeStep(0);});return;
    }
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-install"]){checkInstallUI();return;}
    if([NSProcessInfo.processInfo.arguments containsObject:@"--check-runtime"]){
        if([NSProcessInfo.processInfo.arguments containsObject:@"--auto-lab"]){
            ready=YES;
            Str probe=[NSProcessInfo.processInfo.arguments containsObject:@"--utility"]?@"Utility.exe":
                [NSProcessInfo.processInfo.arguments containsObject:@"--display"]?@"ScreenProbe.exe":@"DeviceProbe.exe";
            Str path=join(home(),probe);
            if([NSProcessInfo.processInfo.arguments containsObject:@"--existing"]){
                path=join(home().stringByDeletingLastPathComponent,@"DeviceLab/Library/Application Support/Vela/Bottles/Staging/drive_c/Vela Auto Fixture/TestLocal.exe");
            }
            emit(@{@"kind":@"chosen",@"v":@"choose",@"paths":@[path]});
            emit(@{@"kind":@"play"});
        }else{
            page=web(NO);afterFirstRender(NO,^{playDevice(0);});
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,40*NSEC_PER_SEC),dispatch_get_main_queue(),^{fprintf(stderr,"Run timed out\n");exit(50);});
        return;
    }
    page=web(NO);
    if([NSProcessInfo.processInfo.arguments containsObject:@"--small"])[page setFrameSize:NSMakeSize(995,705)];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,45*NSEC_PER_SEC),dispatch_get_main_queue(),^{fprintf(stderr,"Ready %d, render timed out\n",ready);exit(25);});
    renderDone(0);
}

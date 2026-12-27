static NSArray *windowSamples(Run *s,int seconds){
    double begin=seconds?NSDate.date.timeIntervalSince1970-seconds:s.recording.timeIntervalSince1970;
    NSMutableArray *out=[NSMutableArray array];
    for(Dict point in s.samples)if([point[@"time"]doubleValue]>begin)[out addObject:point];
    return out;
}
static Dict summary(Run *s,int seconds){
    NSArray *points=windowSamples(s,seconds);if(!points.count)return @{};
    double frames=0,dt=0,gpu=0,peak=0,first=[points.firstObject[@"time"]doubleValue]-[points.firstObject[@"duration"]doubleValue];
    for(Dict v in points){frames+=[v[@"count"]doubleValue];dt+=[v[@"duration"]doubleValue];gpu+=[v[@"gpuMS"]doubleValue]*[v[@"count"]doubleValue];peak=MAX(peak,[v[@"peakMS"]doubleValue]);}
    dt=MAX(dt,[points.lastObject[@"time"]doubleValue]-first);
    if(dt<=0)return @{};
    return @{@"fps":[NSString stringWithFormat:@"%.1f",frames/dt],@"peakMS":@(peak),@"seconds":@(dt),@"gpuMS":@(gpu/MAX(frames,1)),@"count":@(frames)};
}
#include "Charts.inc"
static void hudText(Str text);
static void saveReport(Run *s,BOOL recording){
    NSArray *points=windowSamples(s,recording?0:60);
    Dict stats=summary(s,recording?0:60);if(recording)s.recording=nil;
    if(!points.count){if(s==front)hudText(L(@"report.noFrames"));notice(L(@"report.required"));return;}
    Str folder=join(reports(s.key),[NSString stringWithFormat:@"%.0f",NSDate.date.timeIntervalSince1970*1000]);
    NSMutableArray *packets=[NSMutableArray array];double start=[points.firstObject[@"time"]doubleValue]-[points.firstObject[@"duration"]doubleValue];
    for(Dict p in s.packets)if([p[@"time"]doubleValue]>=start)[packets addObject:p];
    Dict report=@{@"game":s.spec[@"game"],@"source":s.spec[@"backend"],@"points":points,@"packets":packets,@"summary":stats,@"mode":recording?@"recording":@"last-minute"};
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{@autoreleasepool{
        Str payload=encode(report);
        if(!mkdirp(folder)||!payload.length||![bytes(payload)writeToFile:join(folder,@"Report.json") atomically:YES]){notice(L(@"report.error"));return;}
        Str html=localizedHTML(@"report.html");
        Str safe=[payload stringByReplacingOccurrencesOfString:@"<" withString:@"\\u003c"];
        if(![bytes([html stringByReplacingOccurrencesOfString:@"__VELA_REPORT__" withString:safe])writeToFile:join(folder,@"Report.html") atomically:YES]){notice(L(@"report.json"));return;}
        dispatch_async(dispatch_get_main_queue(),^{if(s==front)hudText(L(@"report.saved"));});
        notice(L(@"report.savedDetail"));
    }});

}
static Str pref(Run *s,Str k){return [NSUserDefaults.standardUserDefaults stringForKey:[NSString stringWithFormat:@"Vela2.%@.%@",s.key,k]]?:@"";}
static NSRect gameBounds(int pid){
    NSRect r=NSScreen.mainScreen.visibleFrame;double best=0,top=NSMaxY(NSScreen.screens.firstObject.frame);
    NSArray *windows=CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,kCGNullWindowID));
    for(Dict w in windows)if([w[(id)kCGWindowOwnerPID]intValue]==pid){
        Dict b=w[(id)kCGWindowBounds];double x=[b[@"X"]doubleValue],y=[b[@"Y"]doubleValue],width=[b[@"Width"]doubleValue],h=[b[@"Height"]doubleValue];
        if(width>250&&h>120&&width*h>best){best=width*h;r=NSMakeRect(x,top-y-h,width,h);}
    }return r;
}
static NSPanel *floatPanel(BOOL passive){
    NSPanel *v=[[NSPanel alloc]initWithContentRect:NSMakeRect(0,0,390,280) styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    v.title=L(@"overlay.window");v.backgroundColor=NSColor.clearColor;v.opaque=NO;v.floatingPanel=YES;v.hidesOnDeactivate=NO;v.ignoresMouseEvents=passive;v.releasedWhenClosed=NO;
    v.collectionBehavior=NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorFullScreenAuxiliary|NSWindowCollectionBehaviorStationary|NSWindowCollectionBehaviorIgnoresCycle;v.level=NSStatusWindowLevel+3;v.animationBehavior=NSWindowAnimationBehaviorNone;return v;
}
static void drawHudText(Str text){
    if(!front||!text.length){[fpsPanel orderOut:nil];return;}
    if(!fpsPanel){fpsPanel=floatPanel(YES);fpsText=[NSTextField labelWithString:@""];fpsText.font=[NSFont monospacedDigitSystemFontOfSize:15 weight:NSFontWeightSemibold];fpsText.textColor=NSColor.whiteColor;fpsText.alignment=NSTextAlignmentCenter;fpsText.maximumNumberOfLines=1;
        NSView *v=NSView.new;v.wantsLayer=YES;v.layer.cornerRadius=10;v.layer.backgroundColor=[NSColor colorWithWhite:.07 alpha:.91].CGColor;[v addSubview:fpsText];fpsPanel.contentView=v;}
    fpsText.stringValue=text;CGFloat width=ceil(fpsText.intrinsicContentSize.width)+28;
    NSRect r=gameBounds(front.pid);int code=pref(front,@"corner").intValue;
    [fpsPanel setFrame:NSMakeRect(code%2?NSMaxX(r)-width-20:r.origin.x+20,code>=2?r.origin.y+20:NSMaxY(r)-57,width,37) display:NO];
    fpsText.frame=NSMakeRect(0,8,width,21);[fpsPanel orderFrontRegardless];
}
#ifdef VELA_TEXTURE_LAB
// Let the user see the change even with a high-frequency FPS readout.
// An older dismissal can never hide a newer mode change or another game.
static uint64_t labToast;
static Str labReadout;
static void textureToast(Str text){
    static uint64_t serial;
    uint64_t stamp=labToast=++serial;
    drawHudText(text);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,1250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if(labToast!=stamp)return;
        labToast=0;drawHudText(labReadout);
    });
}
#endif
static void hudText(Str text){
#ifdef VELA_TEXTURE_LAB
    labReadout=[text copy];
    if(labToast)return;
#endif
    drawHudText(text);
}
static void sample(Run *s,Dict point){
    if(s.finished||[point[@"duration"]doubleValue]<=0)return;
    double now=NSDate.date.timeIntervalSince1970;
    if([point[@"time"]doubleValue]<=[s.samples.lastObject[@"time"]doubleValue])return;
#ifdef VELA_TEXTURE_LAB
    if (s.spec[@"env"][@"VELA_TEXTURE_INTERPOLATE"] || s.spec[@"env"][@"VELA_TEXTURE_FOCUS"]) {
        // A fresh rolling window of drawable timestamps supplements the
        // host trace. Never derive either number by multiplying a rate.
        Dict stats=decodeData(bytes(textureStats(s.key,s.started)));
        Dict present=[stats isKindOfClass:NSDictionary.class]?stats[@"presentation"]:nil;
        if ([present isKindOfClass:NSDictionary.class] &&
            ([present[@"state"] isEqual:@"active"] || [present[@"state"] isEqual:@"paused"] || [present[@"state"] isEqual:@"off"]) &&
            [stats[@"pid"] isKindOfClass:NSNumber.class] && [stats[@"pid"] intValue]==s.pid &&
            [present[@"displayFPS"] isKindOfClass:NSNumber.class] &&
            [present[@"gameFPS"] isKindOfClass:NSNumber.class]) {
            NSMutableDictionary *sample=[point mutableCopy];
            if ([present[@"displayFPS"] doubleValue]>0 && [present[@"gameFPS"] doubleValue]>0) {
                sample[@"gameFPS"]=present[@"gameFPS"];
                sample[@"displayFPS"]=present[@"displayFPS"];
            }
            sample[@"frameMode"]=[present[@"state"] isEqual:@"off"]?@"paused":present[@"state"];
            if ([present[@"adaptive"] isKindOfClass:NSNumber.class]) sample[@"frameAdaptive"]=present[@"adaptive"];
            if ([present[@"stale"] isEqual:@YES]) sample[@"presentStalled"]=@YES;
            // Store cumulative counters. Reports can average complete intervals
            // without counting a repeated snapshot twice or mixing A/B phases.
            for (Str name in @[@"generation",@"elapsed",@"game",@"generated",@"gameAgeMS",@"late",@"missedRefreshes",@"visibilityChanges",@"gameDrops",@"generatedDrops"])
                if ([present[name] isKindOfClass:NSNumber.class])
                    sample[[@"present_" stringByAppendingString:name]]=present[name];
            point=sample;
        }
    }
#endif
    [s.samples addObject:point];s.received=now;
    double cutoff=s.recording?MIN(s.recording.timeIntervalSince1970,now-63):now-63;
    while(s.samples.count&&([s.samples.firstObject[@"time"]doubleValue]<cutoff||s.samples.count>1200))[s.samples removeObjectAtIndex:0];
    if(s.recording&&now-s.recording.timeIntervalSince1970>=900)saveReport(s,YES);
    emit(@{@"kind":@"sample",@"v":s.key,@"data":point,@"front":@(s==front),@"recording":@(s.recording!=nil)});
}
static void captureFrames(Run *s,NSData *d){
    Str text=utf(d);if(![text containsString:@"metal-HUD: "]&&![text containsString:@":fps:"])return;
    for(Str line in [text componentsSeparatedByString:@"\n"]){
        if(!string(s.spec[@"client"]).length&&[line containsString:@":fps:wined3d_cs_exec_present"]&&[line containsString:@"@ approx "]){
            double fps=[[[line componentsSeparatedByString:@"@ approx "]lastObject]doubleValue],t=NSDate.date.timeIntervalSince1970;
            if(fps>0&&fps<5000)dispatch_async(dispatch_get_main_queue(),^{
                if(!s.trace.running||t-s.lastTrace>3.0){
                    double dt=s.received>0?MIN(5,MAX(.1,t-s.received)):1;
                    sample(s,@{@"time":@(t),@"count":@(round(dt*fps)),@"duration":@(dt),@"fps":@(fps),@"intervalMS":@(1000/fps),@"estimate":@YES});
                }
            });
            continue;
        }
        NSRange marker=[line rangeOfString:@"metal-HUD: "];if(!marker.length||line.length>16000)continue;
        if(string(s.spec[@"client"]).length&&![line containsString:[NSString stringWithFormat:@"[%d:",s.pid]])continue;
        NSArray *fields=[[line substringFromIndex:NSMaxRange(marker)]componentsSeparatedByString:@","];
        NSMutableArray *ms=[NSMutableArray array],*gpu=[NSMutableArray array];double total=0,peak=0,g=0;
        for(int i=3;i+1<fields.count&&i<1027;i+=2){
            double a=[fields[i]doubleValue],b=[fields[i+1]doubleValue];if(!(a>0&&a<60000&&b>=0&&b<60000))continue;
            [ms addObject:@(a)];[gpu addObject:@(b)];peak=MAX(peak,a);total+=a;g+=b;
        }
        if(!ms.count||ms.count*1000/total>5000)continue;
        double t=NSDate.date.timeIntervalSince1970;
        dispatch_async(dispatch_get_main_queue(),^{
            if(s.finished)return;
            [s.packets addObject:@{@"time":@(t),@"frames":ms,@"gpu":gpu}];
            if(s.packets.count>1200)[s.packets removeObjectAtIndex:0];
            if(!s.trace.running||t-s.lastTrace>3.0)sample(s,@{@"time":@(t),@"count":@(ms.count),@"duration":@(total/1000),@"fps":@(ms.count*1000/total),@"intervalMS":@(total/ms.count),@"peakMS":@(peak),@"gpuMS":@(g/ms.count)});
        });
    }
}
static void trace(Run *s,int pid,NSTask *p,int fd){
    NSMutableData *buffer=NSMutableData.data;BOOL quoted=NO,escape=NO;int depth=0;char chunk[16384];ssize_t len;
    struct proc_taskinfo before={0};uint64_t last=0;mach_timebase_info_data_t scale;mach_timebase_info(&scale);
    while((len=read(fd,chunk,sizeof(chunk)))>0){@autoreleasepool{
        for(int i=0;i<len;i++){
            char c=chunk[i];if(!depth&&c!='{')continue;
            if(buffer.length<=1048576)[buffer appendBytes:&c length:1];
            if(quoted){if(escape)escape=NO;else if(c=='\\')escape=YES;else if(c=='"')quoted=NO;continue;}
            if(c=='"')quoted=YES;else if(c=='{')depth++;else if(c=='}')depth--;
            if(depth)continue;
            Dict report=decodeData(buffer);[buffer setLength:0];
            if([report[@"PID"]intValue]!=pid)continue;
            int best= -1;Dict frames=nil,stats=nil,config=nil;
            for(Dict layer in report[@"Layers"]){
                Dict v=layer[@"Performance Stats"],f=v[@"Presented Frame Stats"];
                if(f[@"Frame Count"]&&[f[@"Frame Count"]intValue]>best){best=[f[@"Frame Count"]intValue];stats=v;frames=f;config=layer[@"Configuration"];}
            }
            double dt=[(stats[@"Duration MCT Seconds"]?:stats[@"Total Duration (sec)"])doubleValue],end=[(stats[@"End MCT Seconds"]?:report[@"Timestamp"])doubleValue];
            if(best<0||dt<=0||dt>10||best/dt>5000)continue;
            Dict intervals=stats[@"Frame-On-Glass Interval Stats"],usage=report[@"Resource Usage"];
            NSMutableDictionary *point=[@{@"time":report[@"Timestamp"]?:@(NSDate.date.timeIntervalSince1970),@"count":@(best),@"duration":@(dt),@"fps":@(best/dt),@"intervalMS":intervals[@"Average (ms)"]?:@0,@"peakMS":intervals[@"Max (ms)"]?:@0,@"gpuMS":frames[@"On-GPU Walltime Stats"][@"Average (ms)"]?:@0,@"cpuWallMS":frames[@"End-to-end Walltime Stats (CPU)"][@"Average (ms)"]?:@0,@"nextDrawableMS":frames[@"Next Drawable Wait Walltime Stats"][@"Average (ms)"]?:@0,@"width":config[@"Width (pixels)"]?:@0,@"height":config[@"Height (pixels)"]?:@0,@"shaders":frames[@"Shader Compiler"][@"Shader Compilations"]?:@0,@"skipped":stats[@"Skipped Frame Stats"][@"Frame Count"]?:@0,@"metalMiB":usage[@"Metal Device Allocated Size (MiB)"]?:@0,@"footprintMiB":usage[@"Physical Footprint (MiB)"]?:@0,@"commandBufferCount":frames[@"Command Buffer Count"]?:@0}mutableCopy];
            struct proc_taskinfo info={0};uint64_t t=mach_absolute_time();
            if(proc_pidinfo(pid,PROC_PIDTASKINFO,0,&info,sizeof(info))==sizeof(info)){
                if(last&&t>last){
                    double k=100./(t-last),rate=1e9*k*.01*scale.denom/scale.numer;
                    point[@"cpuPercent"]=@((info.pti_total_system-before.pti_total_system+info.pti_total_user-before.pti_total_user)*k);
                    point[@"systemPercent"]=@((info.pti_total_system-before.pti_total_system)*k);
                    point[@"machPerSecond"]=@(rate*(uint32_t)(info.pti_syscalls_mach-before.pti_syscalls_mach));
                    point[@"contextSwitchesPerSecond"]=@(rate*(uint32_t)(info.pti_csw-before.pti_csw));
                }last=t;before=info;
            }
            dispatch_async(dispatch_get_main_queue(),^{if(!s.finished&&s.trace==p&&end>s.lastEnd&&(best||s.lastEnd)){s.lastEnd=end;s.lastTrace=NSDate.date.timeIntervalSince1970;sample(s,point);}});
        }
    }}close(fd);
}
static void startTrace(Run *s){
    if(s.trace.running||s.finished||s.pid<2)return;
    int pid=s.pid;
    s.lastTrace=s.received;
    int fd,slave;if(openpty(&fd,&slave,NULL,NULL,NULL))return;fcntl(fd,F_SETFD,FD_CLOEXEC);fcntl(slave,F_SETFD,FD_CLOEXEC);
    NSTask *p=process(@"/usr/bin/metalperftrace",@[@"listen",@"--json",@"--pid",@(pid).stringValue,@"--interval",@"1"],nil,@{});
    NSFileHandle *out=[[NSFileHandle alloc]initWithFileDescriptor:slave closeOnDealloc:YES];p.standardOutput=out;
    if(![p launchAndReturnError:nil]){[out closeFile];close(fd);return;}
    s.trace=p;[out closeFile];dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{trace(s,pid,p,fd);});
}
static void attach(Run *s,int pid){
    if(s.finished)return;stopTrace(s);s.pid=pid;s.lastEnd=0;s.received=NSDate.date.timeIntervalSince1970;refreshFront();
    // A direct Mach9 process and its dialog helper can both hit the
    // Wine server's init_process_tracing during startup. Stagger only
    // the helper. Short commands that already exited need no watcher.
    if([s.spec[@"wine"]hasSuffix:@"/wine/bin/wine"] && ![s.spec[@"client"]length] && ![s.spec[@"watchChild"]boolValue]){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,750*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            if(!s.finished && s.pid==pid && s.task.running)followGamePanels(s);
        });
    }else followGamePanels(s);
    scheduleCompanions(s,pid);
    emit(@{@"kind":@"attached",@"v":s.key,@"pid":@(pid)});
    if([s.spec[@"measure"]boolValue])startTrace(s);
}
#ifdef VELA_TEXTURE_LAB
static Str compareMode(Run *s) {
    if (!s || s.finished || s.pid<=1 || !s.spec[@"env"][@"VELA_TEXTURE_INTERPOLATE"]) return @"";
    Str folder=textureFolder(s.key);
    if (!folder) return @"";
    Str value=utf(limited(join(folder,@"interpolate"),8));
    if ([value isEqual:@"0"]) return @"original";
    if ([value isEqual:@"2"]) return @"adaptive";
    return [value isEqual:@"1"]?@"paired":@"";
}
static BOOL liveFrameMode(Run *s,Str value) {
    Str before=compareMode(s);
    if (!before.length || !setFrameMode(s.key,value)) return NO;
    if (![value isEqual:@"0"]) s.resumeFrameMode=value;
    if (s==front) textureToast([value isEqual:@"0"]?L(@"frame.showOriginal"):
                            [value isEqual:@"2"]?L(@"frame.showAdaptive"):L(@"frame.showPaired"));
    emit(@{@"kind":@"textureChanged",@"v":s.key});
    return YES;
}
static BOOL compareFrames(Run *s) {
    Str mode=compareMode(s);
    if (!mode.length) return NO;
    Str restore=s.resumeFrameMode ?: s.spec[@"env"][@"VELA_TEXTURE_INTERPOLATE"];
    return liveFrameMode(s,[mode isEqual:@"original"]?restore:@"0");
}
#endif
static EventHotKeyRef hot[8];
static EventHandlerRef handler;
static NSTimer *watch;
static Str shortcut=@"⌃⇧V";
static void hidePanel(void){overlayVisible=NO;[panel orderOut:nil];}
static void requestPanel(void){
    if(!front)return;
    if(overlayVisible){hidePanel();return;}
    if(!panel){panel=floatPanel(NO);overlayPage=web(YES);panel.contentView=overlayPage;}
    NSRect r=gameBounds(front.pid);
    [panel setFrame:NSMakeRect(NSMidX(r)-201,NSMidY(r)-144,402,288) display:NO];overlayVisible=YES;
    emit(@{@"kind":@"hudOpen",@"v":front.key,@"recording":@(front.recording!=nil),@"shortcut":shortcut});
}
static OSStatus hotEvent(EventHandlerCallRef call,EventRef event,void*unused){
    EventHotKeyID k={};if(GetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,NULL,sizeof k,NULL,&k)||k.signature!=0x56454c41||!front||NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier!=front.pid)return eventNotHandledErr;
#ifdef VELA_TEXTURE_LAB
    if(k.id==7 && front.spec[@"env"][@"VELA_TEXTURE_INTERPOLATE"]){
        if(!compareFrames(front))notice(L(@"frame.compareError"));
        return noErr;
    }
    if(k.id==6 && front.spec[@"env"][@"VELA_TEXTURE_DIR"] && !front.spec[@"env"][@"VELA_TEXTURE_FRAMES_ONLY"]){
        BOOL on=!textureMode(front.key);
        if(setTextureMode(front.key,on)){
            textureToast(L(on?@"texture.active":@"texture.off"));
            emit(@{@"kind":@"textureChanged",@"v":front.key});
        }
        return noErr;
    }
#endif
    if(k.id==0||k.id==5)requestPanel();
    else emit(@{@"kind":@"hudKey",@"v":front.key,@"key":@(k.id),@"recording":@(front.recording!=nil)});
    return noErr;
}
static void unbind(void){
#ifdef VELA_TEXTURE_LAB
    labToast=0;labReadout=nil;
#endif
    for(unsigned i=0;i<sizeof(hot)/sizeof(hot[0]);i++){if(hot[i])UnregisterEventHotKey(hot[i]);hot[i]=NULL;}
    hidePanel();[fpsPanel orderOut:nil];
}
static void refreshFront(void){
    int pid=NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;
    Run *next=nil;for(Run *s in jobs.allValues)if(s.pid>1&&s.pid==pid){next=s;break;}
    if(!hasTasks()){[watch invalidate];watch=nil;}
    if(!watch&&hasTasks()){
        watch=[NSTimer scheduledTimerWithTimeInterval:.45 repeats:YES block:^(NSTimer*t){refreshFront();}];
        watch.tolerance=.07;
    }
    if(front==next){if(front&&front.received>0&&NSDate.date.timeIntervalSince1970-front.received>3.2){front.received=0;hudText(@"");emit(@{@"kind":@"stale",@"v":front.key});}return;}
    unbind();front=next;if(!next)return;
    if(!handler){EventTypeSpec type={kEventClassKeyboard,kEventHotKeyPressed};InstallEventHandler(GetApplicationEventTarget(),hotEvent,1,&type,NULL,&handler);}
    UInt32 keys[]={kVK_ANSI_V,kVK_ANSI_1,kVK_ANSI_2,kVK_ANSI_3,kVK_ANSI_4,kVK_ANSI_5};
    for(int i=0;i<6;i++){
        if(i==5&&hot[0])break;
        RegisterEventHotKey(keys[i],controlKey|shiftKey,(EventHotKeyID){0x56454c41,(UInt32)i},GetApplicationEventTarget(),0,&hot[i]);
    }
#ifdef VELA_TEXTURE_LAB
    if(front.spec[@"env"][@"VELA_TEXTURE_INTERPOLATE"]){
        RegisterEventHotKey(kVK_ANSI_7,controlKey|shiftKey,(EventHotKeyID){0x56454c41,7},GetApplicationEventTarget(),0,&hot[7]);
        if(!hot[7])notice(L(@"frame.compareConflict"));
    }
    if(front.spec[@"env"][@"VELA_TEXTURE_DIR"] && !front.spec[@"env"][@"VELA_TEXTURE_FRAMES_ONLY"]){
        RegisterEventHotKey(kVK_ANSI_6,controlKey|shiftKey,(EventHotKeyID){0x56454c41,6},GetApplicationEventTarget(),0,&hot[6]);
        if(!hot[6])notice(L(@"texture.conflict"));
    }
#endif
    shortcut=hot[0]?@"⌃⇧V":hot[5]?@"⌃⇧5":@"";
    if(!hot[0]){notice(hot[5]?L(@"overlay.fallback"):L(@"overlay.conflict"));}
    emit(@{@"kind":@"front",@"v":front.key,@"shortcut":shortcut});
}
static void closeHUD(void){unbind();for(Run *s in jobs.allValues)stopTrace(s);[watch invalidate];if(handler)RemoveEventHandler(handler);}
static Str sessionOp(Str a,Str b){
    if([a isEqual:@"readout"]){if(overlayVisible&&overlayReady)[overlayPage callAsyncJavaScript:@"draw('hint',s)" arguments:@{@"s":b} inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];return @"";}
    if([a isEqual:@"dismiss"]){hidePanel();return @"";}
    if([a isEqual:@"text"]){hudText(b);return @"";}
    if([a isEqual:@"panel"]){
        #ifdef VELA_TEST
        if(viewTests()){draw(@"panel",b);return @"";}
#endif
        if(overlayVisible&&front){draw(@"panel",b);[panel orderFrontRegardless];}
        return @"";
    }
    if([a isEqual:@"processes"])return encode(processes());
    if(!safeToken(b))return @"";
    Run *s=jobs[b];
    if([a isEqual:@"folder"]){reveal(reports(b));return @"";}
    if([a isEqual:@"latest"]){
        Str path=reports(b);NSArray *names0=[names(path) sortedArrayUsingSelector:@selector(compare:)];
        for(Str f in names0.reverseObjectEnumerator){Str h=join(join(path,f),@"Report.html");if(regular(h)){[NSWorkspace.sharedWorkspace openURL:url(h)];return @"";}}
        notice(L(@"report.none"));return @"";
    }
    if(!s)return @"";
    if([a isEqual:@"measure"])startTrace(s);
    if([a isEqual:@"activate"]&&s.pid>1)[[NSRunningApplication runningApplicationWithProcessIdentifier:s.pid] activateWithOptions:0];
    if([a isEqual:@"report"])saveReport(s,NO);
    if([a isEqual:@"record"]){
        if(s.recording)saveReport(s,YES);
        else {s.recording=NSDate.date;if(front==s)hudText(L(@"report.started"));}
    }
    if([a isEqual:@"refresh"]&&s==front){hidePanel();requestPanel();}
    return s.recording?@"1":@"0";
}

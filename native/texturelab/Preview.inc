// A small nonactivating presentation surface for an explicit background
// test. It shows the game's Metal output and never reads desktop pixels.
#import <AppKit/AppKit.h>

@interface VLTPreview : NSObject <NSWindowDelegate> {
@public
    NSPanel *panel;
    CAMetalLayer *surface;
    _Atomic bool ready;
}
@end

@implementation VLTPreview
- (void)windowDidChangeOcclusionState:(NSNotification *)notification {
    if (notification.object==panel)
        vfgVisibility((panel.occlusionState & NSWindowOcclusionStateVisible)!=0);
}
- (BOOL)windowShouldClose:(NSWindow *)sender {
    (void)sender;
    // Route the close button to the Wine application's normal quit path.
    [NSApp terminate:nil];
    return NO;
}
- (void)dealloc {
    NSPanel *retired=panel;
    if (retired) dispatch_async(dispatch_get_main_queue(),^{ [retired orderOut:nil]; });
}
@end

static char vltPreviewKey;
static _Atomic bool vltPreviewVisible;
static bool vltPreviewRequested(void) {
    static dispatch_once_t once;
    static bool active;
    dispatch_once(&once,^{
        const char *mode=getenv("VELA_TEXTURE_FOCUS");
        active=mode && !strcmp(mode,"preview") && vltActive();
    });
    return active;
}

static void vltOpenPreview(VLTPreview *preview,id<MTLDevice> device,CGSize size) {
    dispatch_async(dispatch_get_main_queue(),^{
        NSScreen *screen=NSScreen.screens.firstObject;
        if (!screen || !device || size.width<1 || size.height<1) return;
        NSRect r=screen.visibleFrame;
        CGFloat width=MIN(288,r.size.width*0.19);
        NSRect rect=NSMakeRect(NSMaxX(r)-width-16,NSMinY(r)+16,width,
                               round(width*size.height/size.width));
        NSPanel *panel=[[NSPanel alloc] initWithContentRect:rect
            styleMask:NSWindowStyleMaskNonactivatingPanel | NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
            backing:NSBackingStoreBuffered defer:NO];
        if (!panel) return;
        panel.releasedWhenClosed=NO;
        panel.delegate=preview;
        panel.becomesKeyOnlyIfNeeded=YES;
        panel.hidesOnDeactivate=NO;
        panel.level=NSFloatingWindowLevel;
        panel.collectionBehavior=NSWindowCollectionBehaviorIgnoresCycle |
            NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary;
        panel.animationBehavior=NSWindowAnimationBehaviorNone;
        panel.title=@"Vela MetalFX";
        CAMetalLayer *layer=CAMetalLayer.layer;
        layer.device=device;
        layer.pixelFormat=MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly=YES;
        layer.displaySyncEnabled=NO;
        layer.maximumDrawableCount=3;
        layer.allowsNextDrawableTimeout=YES;
        panel.contentView.wantsLayer=YES;
        panel.contentView.layer=layer;
        layer.drawableSize=size;
        preview->panel=panel;
        [panel orderFrontRegardless];
        vfgVisibility((panel.occlusionState & NSWindowOcclusionStateVisible)!=0);
        preview->surface=layer;
        atomic_store(&preview->ready,true);
    });
}

// The presenter's thread can be waited on by the Wine main queue. It must
// never wait for AppKit. Skip the first few frames until the panel exists.
bool vela_preview_requested(void) { return vltPreviewRequested(); }
void *vela_preview_layer(const void *raw) {
    if (!vltPreviewRequested()) return NULL;
    CAMetalLayer *owner=(__bridge CAMetalLayer *)raw;
    if (!owner || owner.pixelFormat!=MTLPixelFormatBGRA8Unorm) return NULL;
    VLTPreview *preview=objc_getAssociatedObject(owner,&vltPreviewKey);
    if (!preview) {
        preview=[VLTPreview new];
        objc_setAssociatedObject(owner,&vltPreviewKey,preview,OBJC_ASSOCIATION_RETAIN);
        vltOpenPreview(preview,owner.device,owner.drawableSize);
    }
    if (!atomic_load(&preview->ready)) return NULL;
    CAMetalLayer *target=preview->surface;
    CGSize requested=owner.drawableSize;
    if (!CGSizeEqualToSize(requested,target.drawableSize)) target.drawableSize=requested;
    SET(vltPreviewVisible,true);
    return (__bridge_retained void *)target;
}

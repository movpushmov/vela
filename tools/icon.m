// AppKit artwork for the Vela icon. Generate each scale directly from paths.
#import <AppKit/AppKit.h>

static NSColor *rgb(unsigned c) {
    return [NSColor colorWithSRGBRed:(c >> 16) / 255.0
                             green:((c >> 8) & 255) / 255.0
                              blue:(c & 255) / 255.0 alpha:1];
}

static void fill(NSBezierPath *path, unsigned top, unsigned bottom, CGFloat angle) {
    NSGradient *gradient = [[NSGradient alloc] initWithStartingColor:rgb(top)
                                                        endingColor:rgb(bottom)];
    [gradient drawInBezierPath:path angle:angle];
}

static void arm(const NSPoint points[4], unsigned top, unsigned bottom) {
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:points[0]];
    for (int i = 1; i < 4; ++i) [path lineToPoint:points[i]];
    [path closePath];
    path.lineJoinStyle = NSLineJoinStyleRound;
    fill(path, top, bottom, -75);
}

static NSData *render(NSInteger pixels) {
    NSRect rect = NSMakeRect(0, 0, 1024, 1024);
    NSBitmapImageRep *bitmap = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL pixelsWide:pixels pixelsHigh:pixels bitsPerSample:8
        samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:0 bitsPerPixel:0];
    bitmap.size = rect.size;
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap];
    NSBezierPath *base = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(rect, 85, 85)
                                                         xRadius:194 yRadius:194];
    NSShadow *shadow = [NSShadow new];
    shadow.shadowOffset = NSMakeSize(0, -10);
    shadow.shadowColor = [NSColor.blackColor colorWithAlphaComponent:0.35];
    shadow.shadowBlurRadius = 18;
    [NSGraphicsContext saveGraphicsState];
    [shadow set];
    [NSColor.blackColor setFill];
    [base fill];
    [NSGraphicsContext restoreGraphicsState];
    fill(base, 0x34363e, 0x101015, -90);
    base.lineWidth = 4;
    [[NSColor.whiteColor colorWithAlphaComponent:0.11] setStroke];
    [base stroke];
    arm((NSPoint[]){{179,759}, {391,759}, {488,527}, {390,289}}, 0xffb261, 0xfb461a);
    arm((NSPoint[]){{432,248}, {644,759}, {841,759}, {631,248}}, 0xffdf98, 0xff692d);
    [NSGraphicsContext restoreGraphicsState];
    return [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc != 2) return 2;
        NSString *dir = [NSString stringWithUTF8String:argv[1]];
        for (NSNumber *size in @[@16, @32, @128, @256, @512]) {
            for (int scale = 1; scale <= 2; ++scale) {
                NSString *file = [NSString stringWithFormat:@"icon_%@x%@%@.png", size, size,
                                   scale == 2 ? @"@2x" : @""];
                if (![render(size.integerValue * scale)
                      writeToFile:[dir stringByAppendingPathComponent:file] atomically:YES]) return 1;
            }
        }
    }
    return 0;
}

// Vela Texture Lab. Single queue, one reusable session, independent stills.
// The 16-pixel halo gives the model context at every internal tile seam.
#import <VideoToolbox/VideoToolbox.h>

enum { VLTBlock = 256, VLTHalo = 16, VLTSide = VLTBlock + 2*VLTHalo };
static VTSuperResolutionScalerConfiguration *vltConfiguration(void) {
    if (!VTSuperResolutionScalerConfiguration.isSupported) return nil;
    return [[VTSuperResolutionScalerConfiguration alloc]
        initWithFrameWidth:VLTSide frameHeight:VLTSide scaleFactor:4
        inputType:VTSuperResolutionScalerConfigurationInputTypeImage
        usePrecomputedFlow:NO
        qualityPrioritization:VTSuperResolutionScalerConfigurationQualityPrioritizationNormal
        revision:VTSuperResolutionScalerConfiguration.defaultRevision];
}
static CVPixelBufferRef vltBuffer(int size) {
    CVPixelBufferRef b = NULL;
    NSDictionary *options = @{(id)kCVPixelBufferIOSurfacePropertiesKey:@{},
                              (id)kCVPixelBufferMetalCompatibilityKey:@YES};
    CVReturn result = CVPixelBufferCreate(NULL, size, size, kCVPixelFormatType_64RGBAHalf,
                                         (__bridge CFDictionaryRef)options, &b);
    return result == kCVReturnSuccess ? b : NULL;
}
static inline int vltMirror(int x, int size) {
    int k = (x + size*2) % (2*size);
    return k < size ? k : 2*size-1-k;
}
static inline uint8_t vltByte(float x) {
    return (uint8_t)fmaxf(0, fminf(255, x + .5f));
}

@interface VLTScaler : NSObject
- (NSData *)scale:(NSData *)rgba width:(int)w height:(int)h error:(NSError **)error;
@end
@implementation VLTScaler {
    VTFrameProcessor *_processor;
    CVPixelBufferRef _small, _large;
    int64_t _time;
}
- (void)dealloc {
    [_processor endSession];
    if (_small) CVPixelBufferRelease(_small);
    if (_large) CVPixelBufferRelease(_large);
}
- (BOOL)prepare:(NSError **)error {
    if (_processor) return YES;
    VTSuperResolutionScalerConfiguration *config = vltConfiguration();
    if (!config || config.configurationModelStatus != VTSuperResolutionScalerConfigurationModelStatusReady)
        return NO;
    if (!_small) _small = vltBuffer(VLTSide);
    if (!_large) _large = vltBuffer(VLTSide*4);
    if (!_small || !_large) return NO;
    VTFrameProcessor *session = VTFrameProcessor.new;
    if (![session startSessionWithConfiguration:config error:error]) return NO;
    _processor = session;
    return YES;
}
- (BOOL)predict:(NSError **)error {
    CMTime time = CMTimeMake(_time++, 30);
    VTFrameProcessorFrame *src = [[VTFrameProcessorFrame alloc] initWithBuffer:_small presentationTimeStamp:time];
    VTFrameProcessorFrame *dst = [[VTFrameProcessorFrame alloc] initWithBuffer:_large presentationTimeStamp:time];
    if (!src || !dst) return NO;
    VTSuperResolutionScalerParameters *parameters = [[VTSuperResolutionScalerParameters alloc]
        initWithSourceFrame:src previousFrame:nil previousOutputFrame:nil opticalFlow:nil
        submissionMode:VTSuperResolutionScalerParametersSubmissionModeRandom destinationFrame:dst];
    return parameters && [_processor processWithParameters:parameters error:error];
}
// Input is a complete opaque base-color map. Use a four-sample box for the
// 4x -> 2x resolve, preserving small detail at a quarter of the 4x footprint.
- (NSData *)scale:(NSData *)rgba width:(int)w height:(int)h error:(NSError **)error {
    if (w < 64 || h < 64 || w > 1024 || h > 1024 || rgba.length != (size_t)(w*h*4)) return nil;
    if (![self prepare:error]) return nil;
    NSMutableData *result = [NSMutableData dataWithLength:w*h*16];
    uint8_t *out = result.mutableBytes;
    const uint8_t *in = rgba.bytes;
    for (int j=0; j<h; j+=VLTBlock) for (int i=0; i<w; i+=VLTBlock) @autoreleasepool {
        if (CVPixelBufferLockBaseAddress(_small,0) != kCVReturnSuccess) return nil;
        uint8_t *base = CVPixelBufferGetBaseAddress(_small);
        size_t pitch = CVPixelBufferGetBytesPerRow(_small);
        for (int y=0; y<VLTSide; ++y) {
            _Float16 *p = (_Float16 *)(base + pitch*y);
            const uint8_t *row = in + 4*w*vltMirror(j+y-VLTHalo,h);
            for (int x=0; x<VLTSide; ++x) {
                const uint8_t *s = row + 4*vltMirror(i+x-VLTHalo,w);
                *p++ = s[0]/255.f; *p++ = s[1]/255.f; *p++ = s[2]/255.f; *p++ = 1;
            }
        }
        CVPixelBufferUnlockBaseAddress(_small,0);
        if (![self predict:error]) return nil;
        if (CVPixelBufferLockBaseAddress(_large,kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) return nil;
        const uint8_t *high = CVPixelBufferGetBaseAddress(_large);
        size_t stride = CVPixelBufferGetBytesPerRow(_large);
        for (int y=0; y<MIN(h-j,VLTBlock)*2; ++y) {
            const uint8_t *row = high + (4*VLTHalo+y*2)*stride;
            const _Float16 *p = (const _Float16 *)row + 16*VLTHalo;
            const _Float16 *q = (const _Float16 *)(row+stride) + 16*VLTHalo;
            uint8_t *d = out + ((j*2+y)*w*2+i*2)*4;
            for (int x=0; x<MIN(w-i,VLTBlock)*2; ++x, p+=8, q+=8) {
                for (int c=0; c<3; ++c)
                    *d++ = vltByte(((float)p[c]+p[4+c]+q[c]+q[4+c])*(255.f/4));
                *d++ = 255;
            }
        }
        CVPixelBufferUnlockBaseAddress(_large,kCVPixelBufferLock_ReadOnly);
    }
    return result;
}
@end

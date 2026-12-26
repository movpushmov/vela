// Per-library cache of derived pixels only. No paths, executable names,
// input images or account IDs in the key. All I/O runs on the worker.
#import <CommonCrypto/CommonDigest.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <unistd.h>

static NSString *vltDirectory, *vltCacheDirectory;
static const NSUInteger vltMiB=1024*1024;
static const NSUInteger vltDiskLimit=512*1024*1024;
static NSMutableDictionary<NSString *,NSNumber *> *vltFiles;
static NSMutableArray<NSString *> *vltOrder;
static NSUInteger vltBytes;

static NSString *vltDigest(NSData *source, int w, int h, int bc) {
    uint8_t digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(source.bytes, (CC_LONG)source.length, digest);
    char hex[65];
    for (int i=0;i<32;i++) snprintf(hex+2*i,3,"%02x",digest[i]);
    return [NSString stringWithFormat:@"v1-%ld-%dx%d-%d-%s.vlt",
        (long)VTSuperResolutionScalerConfiguration.defaultRevision,w,h,bc,hex];
}

static void vltTrim(NSUInteger wanted) {
    while (vltBytes+wanted>vltDiskLimit && vltOrder.count) {
        NSString *key=vltOrder.firstObject;
        NSString *path=[vltCacheDirectory stringByAppendingPathComponent:key];
        if (unlink(path.fileSystemRepresentation)!=0 && errno!=ENOENT) break;
        vltBytes-=vltFiles[key].unsignedIntegerValue;
        [vltFiles removeObjectForKey:key];
        [vltOrder removeObjectAtIndex:0];
    }
}

static void vltLoadIndex(void) {
    vltOrder=NSMutableArray.new;
    vltFiles=NSMutableDictionary.new;
    vltCacheDirectory=[vltDirectory stringByAppendingPathComponent:@"Maps"];
    NSFileManager *manager=NSFileManager.defaultManager;
    if (![manager createDirectoryAtPath:vltCacheDirectory withIntermediateDirectories:NO
                            attributes:@{NSFilePosixPermissions:@0700} error:NULL] &&
        ![manager fileExistsAtPath:vltCacheDirectory]) { vltCacheDirectory=nil; return; }
    if (![vltCacheDirectory isEqual:vltCacheDirectory.stringByResolvingSymlinksInPath]) {
        vltCacheDirectory=nil; return;
    }
    NSRegularExpression *pattern=[NSRegularExpression regularExpressionWithPattern:
        @"^v[0-9]+-[0-9]+-[0-9]+x[0-9]+-[123]-[a-f0-9]{64}\\.vlt$" options:0 error:NULL];
    NSMutableDictionary *ages=NSMutableDictionary.new;
    for (NSString *key in [manager contentsOfDirectoryAtPath:vltCacheDirectory error:NULL]) {
        if (![pattern numberOfMatchesInString:key options:0 range:NSMakeRange(0,key.length)]) continue;
        NSDictionary *d=[manager attributesOfItemAtPath:[vltCacheDirectory stringByAppendingPathComponent:key] error:NULL];
        if (![d.fileType isEqual:NSFileTypeRegular]) continue;
        vltFiles[key]=@(d.fileSize); vltBytes+=d.fileSize;
        ages[key]=d.fileModificationDate?:NSDate.distantPast;
    }
    [vltOrder addObjectsFromArray:[ages keysSortedByValueUsingSelector:@selector(compare:)]];
    vltTrim(0);
}

static NSData *vltCached(NSString *key, NSUInteger size) {
    if (!vltCacheDirectory || vltFiles[key].unsignedIntegerValue!=size+32) return nil;
    NSString *path=[vltCacheDirectory stringByAppendingPathComponent:key];
    int fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if (fd<0) return nil;
    struct stat st;
    if (fstat(fd,&st)!=0 || !S_ISREG(st.st_mode) || st.st_size!=(off_t)size+32) {
        close(fd); return nil;
    }
    unsigned char expected[32],digest[32];
    NSMutableData *result=[NSMutableData dataWithLength:size];
    bool ok=read(fd,expected,32)==32 && read(fd,result.mutableBytes,size)==(ssize_t)size;
    close(fd);
    if (!ok) return nil;
    CC_SHA256(result.bytes,(CC_LONG)size,digest);
    if (memcmp(digest,expected,32)!=0) return nil;
    [vltOrder removeObject:key];
    [vltOrder addObject:key];
    return result;
}

static void vltStore(NSString *key, NSData *pixels) {
    if (!vltCacheDirectory || !pixels.length || pixels.length>16*vltMiB) return;
    struct statfs fs;
    if (statfs(vltCacheDirectory.fileSystemRepresentation,&fs)!=0 ||
        (uint64_t)fs.f_bavail*fs.f_bsize < 3ULL*1024*vltMiB) return;
    NSString *path=[vltCacheDirectory stringByAppendingPathComponent:key];
    vltTrim(pixels.length+32);
    if (vltBytes+pixels.length+32>vltDiskLimit) return;
    uint8_t digest[32];
    CC_SHA256(pixels.bytes,(CC_LONG)pixels.length,digest);
    NSMutableData *sealed=[NSMutableData dataWithBytes:digest length:32];
    [sealed appendData:pixels];
    if (![sealed writeToFile:path options:NSDataWritingAtomic error:NULL]) return;
    vltBytes-=vltFiles[key].unsignedIntegerValue;
    [vltOrder removeObject:key];
    vltFiles[key]=@(sealed.length);
    [vltOrder addObject:key]; vltBytes+=sealed.length;
}

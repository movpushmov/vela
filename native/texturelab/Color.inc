// Decode only the color block. Alpha-tested or translucent surfaces must
// keep the original coverage, so this experiment declines them entirely.
static int vltBC(MTLPixelFormat f) {
    switch (f) {
        case MTLPixelFormatBC1_RGBA: case MTLPixelFormatBC1_RGBA_sRGB: return 1;
        case MTLPixelFormatBC2_RGBA: case MTLPixelFormatBC2_RGBA_sRGB: return 2;
        case MTLPixelFormatBC3_RGBA: case MTLPixelFormatBC3_RGBA_sRGB: return 3;
        default: return 0;
    }
}
static bool vltSRGB(MTLPixelFormat f) {
    return f == MTLPixelFormatBC1_RGBA_sRGB || f == MTLPixelFormatBC2_RGBA_sRGB ||
           f == MTLPixelFormatBC3_RGBA_sRGB;
}
static void vlt565(uint16_t src, uint8_t rgb[3]) {
    int r=src>>11, g=(src>>5)&63, b=src&31;
    rgb[0]=(r<<3)|(r>>2); rgb[1]=(g<<2)|(g>>4); rgb[2]=(b<<3)|(b>>2);
}
typedef enum { VLTColor, VLTInvalid, VLTCutout, VLTNormal, VLTFlat, VLTEnd } VLTKind;
static NSData *vltDecode(NSData *blocks, int w, int h, int bc, VLTKind *kind) {
    *kind=VLTInvalid;
    int step=bc==1?8:16;
    if (w < 4 || h < 4 || w > 1024 || h > 1024 || (w|h)&3 || bc < 1 || bc > 3 ||
        blocks.length != (size_t)(w*h/16*step)) return nil;
    const uint8_t *s=blocks.bytes;
    NSMutableData *pixels=[NSMutableData dataWithLength:w*h*4];
    uint8_t *out=pixels.mutableBytes;
    int blue=0, chroma=0, low=255, high=0, axis=0;
    *kind=VLTCutout;
    for (int by=0;by<h;by+=4) for (int bx=0;bx<w;bx+=4,s+=step) {
        if (bc==2) {
            for (int i=0;i<8;i++) if (s[i]!=255) return nil;
        } else if (bc==3) {
            uint64_t codes=0;
            memcpy(&codes,s+2,6);
            for (int i=0;i<16;i++,codes>>=3) {
                unsigned code=codes&7;
                if (code==0 ? s[0]!=255 : code==1 ? s[1]!=255 :
                    !(s[0]<=s[1] && code==7) && !(s[0]==255 && s[1]==255 && code<=5)) return nil;
            }
        }
        const uint8_t *b=s+step-8;
        uint16_t x=b[0]|(b[1]<<8), y=b[2]|(b[3]<<8);
        bool three=bc==1 && x<=y;
        uint8_t c[4][3]={{0}};
        vlt565(x,c[0]); vlt565(y,c[1]);
        for (int k=0;k<3;k++) {
            c[2][k]=three ? (c[0][k]+c[1][k])/2 : (2*c[0][k]+c[1][k]+1)/3;
            c[3][k]=(c[0][k]+2*c[1][k]+1)/3;
        }
        for (int j=0;j<4;j++) for (int i=0;i<4;i++) {
            int code=(b[4+j]>>(2*i))&3;
            if (three && code==3) return nil;
            int r=c[code][0],g=c[code][1],v=c[code][2];
            int light=(r+g*2+v)/4;
            low=MIN(low,light); high=MAX(high,light);
            blue+=v>158 && v>g+20 && v>r+20;
            axis+=(r<4||r>251) && (v<4||v>251);
            chroma+=MAX(MAX(r,g),v)-MIN(MIN(r,g),v)>=8;
            uint8_t *d=out+((by+j)*w+bx+i)*4;
            d[0]=r; d[1]=g; d[2]=v; d[3]=255;
        }
    }
    // Conservative rejection of normal maps, packed channels, masks and
    // nearly uniform images. A color heuristic cannot identify every material.
    int n=w*h;
    if (blue*3>n || axis*3>n) { *kind=VLTNormal; return nil; }
    if (high-low<28 || chroma*25<n) { *kind=VLTFlat; return nil; }
    *kind=VLTColor;
    return pixels;
}
static bool vltValidate(NSData *original, NSData *scaled, int w, int h) {
    if (original.length!=(size_t)(w*h*4) || scaled.length!=original.length*4) return false;
    const uint8_t *in=original.bytes,*out=scaled.bytes;
    uint64_t sum=0;
    for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
        const uint8_t *p=out+(y*2*w*2+x*2)*4;
        for (int k=0;k<3;k++) {
            int avg=(p[k]+p[k+4]+p[k+8*w]+p[k+8*w+4]+2)/4;
            sum+=abs(avg-in[k]);
        }
        in+=4;
    }
    return sum < (uint64_t)w*h*3*20;
}
// No GPU waits. Build the entire mip pyramid before exposing its first level.
// At distance, keep color and contrast near the source with a 50% anchor.
static void vltMips(id<MTLTexture> tex, NSData *scaled, NSData *original) {
    int w=(int)tex.width,h=(int)tex.height;
    [tex replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:scaled.bytes bytesPerRow:w*4];
    const uint8_t *s=scaled.bytes,*ref=original.bytes;
    NSMutableData *scratch=[NSMutableData dataWithLength:original.length];
    uint8_t *dst=scratch.mutableBytes;
    for (NSUInteger level=1;level<tex.mipmapLevelCount;level++) {
        int nx=MAX(1,w/2),ny=MAX(1,h/2);
        int xstep=w>1?4:0,ystep=h>1?w*4:0;
        for (int y=0;y<ny;y++) for (int x=0;x<nx;x++) {
            const uint8_t *p=s+2*y*ystep+2*x*xstep;
            int base=(y*nx+x)*4;
            for (int c=0;c<3;c++) {
                int a=(p[c]+p[xstep+c]+p[ystep+c]+p[xstep+ystep+c]+2)/4;
                dst[base+c]=level==1?(a+ref[base+c]+1)/2:a;
            }
            dst[base+3]=255;
        }
        [tex replaceRegion:MTLRegionMake2D(0,0,nx,ny) mipmapLevel:level withBytes:dst bytesPerRow:nx*4];
        w=nx; h=ny; s=dst;
    }
}

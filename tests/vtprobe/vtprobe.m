// vtprobe: finds out which H.264 decoding requests VideoToolbox accepts on this Mac.
//
// The baseline copies what FFmpeg n7.1 does in libavcodec/videotoolbox.c
// (videotoolbox_start), then one thing at a time is changed. Every attempt runs in
// its own process with a time limit, so that a crash or a hang costs one line only.
//
// Usage: vtprobe                     run everything, write ~/Desktop/vtprobe-result.txt
//        vtprobe --validate-samples  only check that the built-in streams decode (CI)

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <IOKit/IOKitLib.h>
#import <OpenGL/OpenGL.h>
#import <VideoToolbox/VideoToolbox.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

typedef struct {
    const char *name, *desc;
    const uint8_t *data;
    size_t size;
    int w, h, frames;
    uint8_t grid[16]; // brightness of the last frame, 4x4
} Sample;

#include "samples.h"
#define NUM_SAMPLES ((int)(sizeof(kSamples) / sizeof(kSamples[0])))

#define CASE_TIMEOUT 6.0   // seconds per attempt
#define TOTAL_TIME   52.0  // no new attempt after this many seconds

// ---------------------------------------------------------------- the attempts

enum { SPEC_REQUIRE, SPEC_ENABLE, SPEC_NONE, SPEC_DECODER_ID, SPEC_GPU };
enum { FMT_FFMPEG, FMT_ATOMS_ONLY, FMT_PARAMETER_SETS };
enum { A_PIX = 1, A_IOSURFACE = 2, A_SIZE = 4, A_IOSURFACE_GL = 8, A_GL = 16, A_NULL = 32 };
#define A_FFMPEG (A_PIX | A_IOSURFACE | A_SIZE | A_IOSURFACE_GL)
#define P420V kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange

typedef struct {
    const char *group;
    char name[64];
    int sample, spec, listIndex, fmt, attrs;
    OSType pix;
    bool vda, glContext;
} Case;

static Case gCases[128];
static int gNumCases;

static int sampleIndex(const char *name)
{
    for (int i = 0; i < NUM_SAMPLES; i++)
        if (!strcmp(kSamples[i].name, name)) return i;
    fprintf(stderr, "no sample %s\n", name);
    exit(2);
}

static Case *add(const char *group, const char *name)
{
    Case *c = &gCases[gNumCases++];
    c->group = group;
    strlcpy(c->name, name, sizeof(c->name));
    c->attrs = A_FFMPEG;
    c->pix = P420V;
    return c;
}

static void buildCases(void)
{
    Case *c;
    char buf[64];

    add("BASELINE", "exactly as FFmpeg/Pheme");

    const char *g = "DECODER CHOICE";
    add(g, "hardware enabled, not required")->spec = SPEC_ENABLE;
    add(g, "no hardware wish at all")->spec = SPEC_NONE;
    for (int i = 0; i < 4; i++) {
        snprintf(buf, sizeof(buf), "decoder ID, H.264 list entry %d", i + 1);
        c = add(g, buf);
        c->spec = SPEC_DECODER_ID;
        c->listIndex = i;
    }
    add(g, "required + this GPU's registry ID")->spec = SPEC_GPU;

    g = "OLD VDA API";
    static const char *const vdaSamples[] = { "pheme", "s640_main30", "s720_main31", "s720_high32", "s1080_high40" };
    for (int i = 0; i < 5; i++) {
        int s = sampleIndex(vdaSamples[i]);
        c = add(g, kSamples[s].desc);
        c->sample = s;
        c->vda = true;
    }
    c = add(g, "Pheme frame, 2vuy output");
    c->vda = true;
    c->pix = kCVPixelFormatType_422YpCbCr8;
    c = add(g, "Pheme frame, no attributes");
    c->vda = true;
    c->attrs = A_NULL;

    g = "SIZE / PROFILE / LEVEL";
    for (int i = 1; i < NUM_SAMPLES; i++) {
        c = add(g, kSamples[i].desc);
        c->sample = i;
    }

    g = "PIXEL FORMAT";
    c = add(g, "none given"); c->attrs &= ~A_PIX;
    add(g, "420f")->pix = kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
    add(g, "2vuy")->pix = kCVPixelFormatType_422YpCbCr8;
    add(g, "BGRA")->pix = kCVPixelFormatType_32BGRA;
    add(g, "y420 (planar)")->pix = kCVPixelFormatType_420YpCbCr8Planar;

    g = "BUFFER ATTRIBUTES";
    add(g, "without IOSurface properties")->attrs &= ~A_IOSURFACE;
    add(g, "without width and height")->attrs &= ~A_SIZE;
    add(g, "without IOSurface-OpenGL flag")->attrs &= ~A_IOSURFACE_GL;
    c = add(g, "plain OpenGL flag instead"); c->attrs = (c->attrs & ~A_IOSURFACE_GL) | A_GL;
    add(g, "both OpenGL flags")->attrs |= A_GL;
    add(g, "pixel format only")->attrs = A_PIX;
    add(g, "empty dictionary")->attrs = 0;
    add(g, "none at all (NULL)")->attrs = A_NULL;

    g = "FORMAT DESCRIPTION / CONTEXT";
    add(g, "avcC only in the description")->fmt = FMT_ATOMS_ONLY;
    add(g, "description made from SPS/PPS")->fmt = FMT_PARAMETER_SETS;
    add(g, "OpenGL context created first")->glContext = true;

    g = "SEVERAL CHANGES TOGETHER";
    static const char *const loose[] = { "s640_main30", "s720_main31", "s720_high32", "s1080_high40" };
    for (int i = 0; i < 4; i++) {
        int s = sampleIndex(loose[i]);
        for (int spec = SPEC_REQUIRE; spec <= SPEC_ENABLE; spec++) {
            snprintf(buf, sizeof(buf), "%s, NULL%s", kSamples[s].desc, spec == SPEC_REQUIRE ? "" : ", enable");
            c = add(g, buf);
            c->sample = s;
            c->spec = spec;
            c->attrs = A_NULL;
            c->fmt = FMT_PARAMETER_SETS;
        }
    }

    add("BASELINE AGAIN", "exactly as FFmpeg/Pheme");
}

// ---------------------------------------------------------------- small helpers

static double now(void)
{
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e9;
}

static const char *statusName(int s)
{
    switch (s) {
    case 0: return "noErr";
    case -12900: return "PropertyNotSupported";
    case -12901: return "PropertyReadOnly";
    case -12902: return "Parameter";
    case -12903: return "InvalidSession";
    case -12904: return "AllocationFailed";
    case -12905: return "PixelTransferNotSupported";
    case -12906: return "CouldNotFindVideoDecoder";
    case -12907: return "CouldNotCreateInstance";
    case -12908: return "CouldNotFindVideoEncoder";
    case -12909: return "VideoDecoderBadData";
    case -12910: return "VideoDecoderUnsupportedDataFormat";
    case -12911: return "VideoDecoderMalfunction";
    case -12912: return "VideoEncoderMalfunction";
    case -12913: return "VideoDecoderNotAvailableNow";
    case -12914: return "ImageRotationNotSupported";
    case -12915: return "VideoEncoderNotAvailableNow";
    case -12916: return "FormatDescriptionChangeNotSupported";
    case -12917: return "InsufficientSourceColorData";
    case -12918: return "CouldNotCreateColorCorrectionData";
    case -12470: return "VDA HardwareNotSupported";
    case -12471: return "VDA FormatNotSupported";
    case -12472: return "VDA ConfigurationError";
    case -12473: return "VDA DecoderFailed";
    case -12710: return "CMFormatDescription InvalidParameter";
    case -12711: return "CMFormatDescription AllocationFailed";
    case -8969: return "codecBadData";
    case -8960: return "codecErr";
    case -50: return "paramErr";
    case -108: return "memFullErr";
    default: return "?";
    }
}

static const char *fourcc(OSType t, char out[16])
{
    char c[4] = { (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t };
    for (int i = 0; i < 4; i++)
        if (c[i] < 32 || c[i] > 126) {
            snprintf(out, 16, "0x%x", (unsigned)t);
            return out;
        }
    snprintf(out, 16, "%.4s", c);
    return out;
}

// A CFString constant that may not exist on this macOS
static CFStringRef constant(const char *symbol)
{
    CFStringRef *p = (CFStringRef *)dlsym(RTLD_DEFAULT, symbol);
    return p ? *p : NULL;
}

// Lines for the parent process start with '@'
static void tell(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void tell(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("\n@");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static CFMutableDictionaryRef newDict(void)
{
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void setInt(CFMutableDictionaryRef d, CFStringRef key, int v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt32Type, &v);
    CFDictionarySetValue(d, key, n);
    CFRelease(n);
}

// ---------------------------------------------------------------- the stream

typedef struct {
    const uint8_t *sps, *pps;
    size_t spsSize, ppsSize;
    NSMutableArray<NSMutableData *> *frames; // NAL units with 4-byte lengths, as FFmpeg passes them
} Stream;

static Stream parseStream(const Sample *s)
{
    Stream st = { 0 };
    st.frames = [[NSMutableArray alloc] init];
    const uint8_t *p = s->data, *end = p + s->size;
    while (p + 3 < end) {
        if (p[0] || p[1] || p[2] != 1) { p++; continue; }
        const uint8_t *nal = p + 3, *q = nal;
        while (q + 3 <= end && (q[0] || q[1] || q[2] > 1)) q++;
        if (q + 3 > end) q = end;
        const uint8_t *next = q;
        while (q > nal && q[-1] == 0) q--; // trailing zeros are not part of the NAL unit
        size_t size = (size_t)(q - nal);
        int type = nal[0] & 31;
        if (type == 7 && !st.sps) { st.sps = nal; st.spsSize = size; }
        else if (type == 8 && !st.pps) { st.pps = nal; st.ppsSize = size; }
        else if (type == 1 || type == 5) {
            if (nal[1] & 0x80) // first_mb_in_slice == 0: a new picture
                [st.frames addObject:[NSMutableData data]];
            uint32_t be = CFSwapInt32HostToBig((uint32_t)size);
            [st.frames.lastObject appendBytes:&be length:4];
            [st.frames.lastObject appendBytes:nal length:size];
        }
        p = next;
    }
    return st;
}

static CFDataRef makeAvcC(const Stream *st)
{
    NSMutableData *d = [NSMutableData data];
    uint8_t head[8] = { 1, st->sps[1], st->sps[2], st->sps[3], 0xff, 0xe1,
                        (uint8_t)(st->spsSize >> 8), (uint8_t)st->spsSize };
    uint8_t mid[3] = { 1, (uint8_t)(st->ppsSize >> 8), (uint8_t)st->ppsSize };
    [d appendBytes:head length:8];
    [d appendBytes:st->sps length:st->spsSize];
    [d appendBytes:mid length:3];
    [d appendBytes:st->pps length:st->ppsSize];
    return (CFDataRef)[d retain];
}

// ---------------------------------------------------------------- one attempt (child process)

static struct {
    int callbacks, images, lastStatus, firstError;
    OSType pix;
    int w, h, worst; // worst: largest brightness difference, -1 = not compared
    bool ioSurface;
    const Sample *sample;
} gOut;

static void checkImage(CVImageBufferRef img)
{
    const Sample *s = gOut.sample;
    gOut.pix = CVPixelBufferGetPixelFormatType(img);
    gOut.w = (int)CVPixelBufferGetWidth(img);
    gOut.h = (int)CVPixelBufferGetHeight(img);
    gOut.ioSurface = CVPixelBufferGetIOSurface(img) != NULL;
    gOut.worst = -1;
    if (gOut.images != s->frames) return; // the reference is the last frame

    int step = 1, offset = 0;
    bool full = gOut.pix == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
    if (gOut.pix == kCVPixelFormatType_422YpCbCr8) { step = 2; offset = 1; }
    else if (!full && gOut.pix != P420V && gOut.pix != kCVPixelFormatType_420YpCbCr8Planar) return;
    if (gOut.w < s->w || gOut.h < s->h) return;
    if (CVPixelBufferLockBaseAddress(img, kCVPixelBufferLock_ReadOnly)) return;
    bool planar = CVPixelBufferIsPlanar(img);
    const uint8_t *base = planar ? CVPixelBufferGetBaseAddressOfPlane(img, 0) : CVPixelBufferGetBaseAddress(img);
    size_t stride = planar ? CVPixelBufferGetBytesPerRowOfPlane(img, 0) : CVPixelBufferGetBytesPerRow(img);
    if (base) {
        gOut.worst = 0;
        for (int gy = 0; gy < 4; gy++)
            for (int gx = 0; gx < 4; gx++) {
                double t = 0;
                long n = 0;
                for (int y = gy * s->h / 4; y < (gy + 1) * s->h / 4; y++)
                    for (int x = gx * s->w / 4; x < (gx + 1) * s->w / 4; x++, n++)
                        t += base[y * stride + x * step + offset];
                t /= n;
                if (full) t = 16 + t * 219 / 255;
                int diff = (int)(fabs(t - s->grid[gy * 4 + gx]) + 0.5);
                if (diff > gOut.worst) gOut.worst = diff;
            }
    }
    CVPixelBufferUnlockBaseAddress(img, kCVPixelBufferLock_ReadOnly);
}

static void gotFrame(OSStatus status, CVImageBufferRef img)
{
    gOut.callbacks++;
    gOut.lastStatus = status;
    if (status && !gOut.firstError) gOut.firstError = status;
    if (img) {
        gOut.images++;
        checkImage(img);
    }
}

static void vtCallback(void *ctx, void *src, OSStatus status, VTDecodeInfoFlags flags,
                       CVImageBufferRef img, CMTime pts, CMTime dur)
{
    gotFrame(status, img);
}

static void vdaCallback(void *ctx, CFDictionaryRef info, OSStatus status, uint32_t flags, CVImageBufferRef img)
{
    gotFrame(status, img);
}

// Which video driver did the system load into this process?
static void tellDrivers(void)
{
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char *path = _dyld_get_image_name(i);
        const char *base = path ? strrchr(path, '/') : NULL;
        if (base && (strstr(base, "VADriver") || strstr(base, "GVA")))
            tell("drv %s", base + 1);
    }
}

static void tellFrames(int submitError)
{
    char f[16];
    tell("dec %d %d %d %d %s %d %d %d %d", submitError, gOut.callbacks, gOut.images,
         gOut.firstError ? gOut.firstError : gOut.lastStatus,
         gOut.images ? fourcc(gOut.pix, f) : "-", gOut.w, gOut.h, gOut.worst, gOut.ioSurface);
}

static CFMutableDictionaryRef makeAttributes(const Case *c, const Sample *s)
{
    if (c->attrs & A_NULL) return NULL;
    CFMutableDictionaryRef a = newDict();
    if (c->attrs & A_PIX) setInt(a, kCVPixelBufferPixelFormatTypeKey, (int)c->pix);
    if (c->attrs & A_IOSURFACE) {
        CFMutableDictionaryRef empty = newDict();
        CFDictionarySetValue(a, kCVPixelBufferIOSurfacePropertiesKey, empty);
        CFRelease(empty);
    }
    if (c->attrs & A_SIZE) {
        setInt(a, kCVPixelBufferWidthKey, s->w);
        setInt(a, kCVPixelBufferHeightKey, s->h);
    }
    if (c->attrs & A_IOSURFACE_GL)
        CFDictionarySetValue(a, kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey, kCFBooleanTrue);
    if (c->attrs & A_GL)
        CFDictionarySetValue(a, kCVPixelBufferOpenGLCompatibilityKey, kCFBooleanTrue);
    return a;
}

// VTCopyVideoDecoderList is exported but in no public header
static NSArray *decoderList(OSStatus *status)
{
    OSStatus (*copy)(CFDictionaryRef, CFArrayRef *) = dlsym(RTLD_DEFAULT, "VTCopyVideoDecoderList");
    CFArrayRef list = NULL;
    *status = copy ? copy(NULL, &list) : 1;
    return (NSArray *)list;
}

static bool isH264(NSDictionary *d)
{
    for (id v in d.allValues)
        if ([v isKindOfClass:NSNumber.class] && [v unsignedIntValue] == kCMVideoCodecType_H264) return true;
    return false;
}

static NSString *decoderID(NSDictionary *d)
{
    CFStringRef key = constant("kVTVideoDecoderList_DecoderID");
    id v = d[key ? (NSString *)key : @"DecoderID"];
    if ([v isKindOfClass:NSString.class]) return v;
    for (id x in d.allValues)
        if ([x isKindOfClass:NSString.class] && [x hasPrefix:@"com."]) return x;
    return nil;
}

static uint64_t gpuRegistryID(void)
{
    uint64_t result = 0;
    io_service_t s = IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("IOAccelerator"));
    if (s) {
        IORegistryEntryGetRegistryEntryID(s, &result);
        IOObjectRelease(s);
    }
    return result;
}

static void runVDA(const Case *c, const Sample *s, const Stream *st)
{
    void *lib = dlopen("/System/Library/Frameworks/VideoDecodeAcceleration.framework/VideoDecodeAcceleration", RTLD_NOW);
    if (!lib) { tell("skip framework not on this macOS"); return; }
    typedef void (*Callback)(void *, CFDictionaryRef, OSStatus, uint32_t, CVImageBufferRef);
    OSStatus (*create)(CFDictionaryRef, CFDictionaryRef, Callback, void *, void **) = dlsym(lib, "VDADecoderCreate");
    OSStatus (*decode)(void *, uint32_t, CFTypeRef, CFDictionaryRef) = dlsym(lib, "VDADecoderDecode");
    OSStatus (*flush)(void *, uint32_t) = dlsym(lib, "VDADecoderFlush");
    OSStatus (*destroy)(void *) = dlsym(lib, "VDADecoderDestroy");
    CFStringRef kW = constant("kVDADecoderConfiguration_Width"), kH = constant("kVDADecoderConfiguration_Height"),
                kF = constant("kVDADecoderConfiguration_SourceFormat"), kA = constant("kVDADecoderConfiguration_avcCData");
    if (!create || !decode || !flush || !destroy || !kW || !kH || !kF || !kA) {
        tell("skip functions not on this macOS");
        return;
    }
    CFMutableDictionaryRef conf = newDict();
    setInt(conf, kW, s->w);
    setInt(conf, kH, s->h);
    setInt(conf, kF, 'avc1');
    CFDictionarySetValue(conf, kA, makeAvcC(st));
    void *dec = NULL;
    tell("stage create");
    OSStatus err = create(conf, makeAttributes(c, s), vdaCallback, NULL, &dec);
    tell("create %d", (int)err);
    tellDrivers();
    if (err || !dec) return;
    tell("vda");
    tell("stage decode");
    for (NSData *f in st->frames)
        if ((err = decode(dec, 0, (CFDataRef)f, NULL))) break;
    OSStatus ferr = flush(dec, 1 /* kVDADecoderFlush_EmitFrames */);
    tellFrames(err ? err : ferr);
    tell("stage release");
    destroy(dec);
}

static void runVT(const Case *c, const Sample *s, const Stream *st)
{
    OSStatus err;
    CFMutableDictionaryRef spec = newDict(), atoms = newDict();
    CFDictionarySetValue(atoms, CFSTR("avcC"), makeAvcC(st));

    switch (c->spec) {
    case SPEC_GPU: {
        CFStringRef key = constant("kVTVideoDecoderSpecification_RequiredDecoderGPURegistryID");
        uint64_t reg = gpuRegistryID();
        if (!key || !reg) { tell("skip no such key, or no GPU driver"); return; }
        CFDictionarySetValue(spec, key, (CFNumberRef)@(reg));
    } // fall through
    case SPEC_REQUIRE:
        CFDictionarySetValue(spec, kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder, kCFBooleanTrue);
        break;
    case SPEC_ENABLE:
        CFDictionarySetValue(spec, kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder, kCFBooleanTrue);
        break;
    case SPEC_DECODER_ID: {
        OSStatus ls;
        int n = 0;
        NSString *found = nil;
        for (NSDictionary *d in decoderList(&ls))
            if (isH264(d) && n++ == c->listIndex) found = decoderID(d);
        if (!found) { tell("skip no such entry"); return; }
        tell("note %s", found.UTF8String);
        CFStringRef key = constant("kVTVideoDecoderSpecification_DecoderID");
        CFDictionarySetValue(spec, key ? key : CFSTR("DecoderID"), (CFStringRef)found);
        // Enabled as well: without it a hardware decoder may be left out
        CFDictionarySetValue(spec, kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder, kCFBooleanTrue);
        break;
    }
    }

    // FFmpeg hands the same dictionary to the format description and to the session
    CMVideoFormatDescriptionRef fmt = NULL;
    if (c->fmt == FMT_PARAMETER_SETS) {
        const uint8_t *sets[2] = { st->sps, st->pps };
        size_t sizes[2] = { st->spsSize, st->ppsSize };
        err = CMVideoFormatDescriptionCreateFromH264ParameterSets(NULL, 2, sets, sizes, 4, &fmt);
    } else {
        CFMutableDictionaryRef ext = spec;
        if (c->fmt == FMT_ATOMS_ONLY) ext = newDict();
        CFDictionarySetValue(ext, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
        err = CMVideoFormatDescriptionCreate(NULL, kCMVideoCodecType_H264, s->w, s->h, ext, &fmt);
    }
    if (err) { tell("fmt %d", (int)err); return; }

    if (c->glContext) {
        CGLPixelFormatAttribute pa[] = { kCGLPFAAccelerated, kCGLPFAAllowOfflineRenderers, 0 };
        CGLPixelFormatObj pf = NULL;
        CGLContextObj ctx = NULL;
        GLint n = 0;
        CGLError ge = CGLChoosePixelFormat(pa, &pf, &n);
        if (!ge && pf) ge = CGLCreateContext(pf, NULL, &ctx);
        if (ge || !ctx) { tell("skip no accelerated OpenGL (CGL error %d)", ge); return; }
        CGLSetCurrentContext(ctx);
    }

    VTDecompressionOutputCallbackRecord cb = { vtCallback, NULL };
    VTDecompressionSessionRef session = NULL;
    tell("stage create");
    double t = now();
    err = VTDecompressionSessionCreate(NULL, fmt, CFDictionaryGetCount(spec) ? spec : NULL,
                                       makeAttributes(c, s), &cb, &session);
    tell("create %d", (int)err);
    tellDrivers();
    if (err || !session) return;

    CFTypeRef hw = NULL;
    err = VTSessionCopyProperty(session, kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder, NULL, &hw);
    tell("hw %d %d", (int)err, hw == kCFBooleanTrue);

    tell("stage decode");
    err = 0;
    for (NSData *f in st->frames) {
        CMBlockBufferRef block = NULL;
        CMSampleBufferRef sample = NULL;
        err = CMBlockBufferCreateWithMemoryBlock(NULL, (void *)f.bytes, f.length, kCFAllocatorNull, NULL,
                                                 0, f.length, 0, &block);
        if (!err) err = CMSampleBufferCreate(NULL, block, TRUE, NULL, NULL, fmt, 1, 0, NULL, 0, NULL, &sample);
        if (!err) err = VTDecompressionSessionDecodeFrame(session, sample, 0, NULL, NULL);
        if (!err) err = VTDecompressionSessionWaitForAsynchronousFrames(session);
        if (sample) CFRelease(sample);
        if (block) CFRelease(block);
        if (err) break;
    }
    tellFrames(err);
    tell("ms %d", (int)((now() - t) * 1000));
    tell("stage release");
    VTDecompressionSessionInvalidate(session);
    CFRelease(session);
}

static void runCase(const Case *c)
{
    const Sample *s = &kSamples[c->sample];
    gOut.sample = s;
    Stream st = parseStream(s);
    if (!st.sps || !st.pps || (int)st.frames.count != s->frames) {
        tell("skip built-in stream is damaged (%d frames)", (int)st.frames.count);
        return;
    }
    if (c->vda) runVDA(c, s, &st);
    else runVT(c, s, &st);
    tell("done");
}

// ---------------------------------------------------------------- system facts (child process)

static NSString *sysctlString(const char *name)
{
    char buf[256] = "";
    size_t size = sizeof(buf) - 1;
    return sysctlbyname(name, buf, &size, NULL, 0) ? @"?" : @(buf);
}

static void printInfo(void)
{
    NSOperatingSystemVersion v = NSProcessInfo.processInfo.operatingSystemVersion;
    uint64_t mem = 0;
    size_t size = sizeof(mem);
    sysctlbyname("hw.memsize", &mem, &size, NULL, 0);
    printf("macOS:   %ld.%ld.%ld (%s)\n", (long)v.majorVersion, (long)v.minorVersion, (long)v.patchVersion,
           sysctlString("kern.osversion").UTF8String);
    printf("Model:   %s, %s, %llu GB\n", sysctlString("hw.model").UTF8String,
           sysctlString("machdep.cpu.brand_string").UTF8String, mem >> 30);

    io_iterator_t it = 0;
    io_service_t dev;
    IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("IOPCIDevice"), &it);
    while (it && (dev = IOIteratorNext(it))) {
        NSData *cls = [(id)IORegistryEntryCreateCFProperty(dev, CFSTR("class-code"), NULL, 0) autorelease];
        NSData *model = [(id)IORegistryEntryCreateCFProperty(dev, CFSTR("model"), NULL, 0) autorelease];
        NSData *vid = [(id)IORegistryEntryCreateCFProperty(dev, CFSTR("vendor-id"), NULL, 0) autorelease];
        NSData *did = [(id)IORegistryEntryCreateCFProperty(dev, CFSTR("device-id"), NULL, 0) autorelease];
        if ([cls isKindOfClass:NSData.class] && cls.length >= 3 && ((const uint8_t *)cls.bytes)[2] == 3) {
            NSString *name = [model isKindOfClass:NSData.class]
                ? [[[NSString alloc] initWithData:model encoding:NSUTF8StringEncoding] autorelease] : nil;
            printf("GPU:     %s (%04x:%04x)\n", name ? name.UTF8String : "unnamed",
                   vid.length >= 2 ? *(const uint16_t *)vid.bytes : 0, did.length >= 2 ? *(const uint16_t *)did.bytes : 0);
        }
        IOObjectRelease(dev);
    }
    if (it) IOObjectRelease(it);
    it = 0;
    IOServiceGetMatchingServices(kIOMasterPortDefault, IOServiceMatching("IOAccelerator"), &it);
    while (it && (dev = IOIteratorNext(it))) {
        io_name_t cls = "";
        CFMutableDictionaryRef props = NULL;
        IOObjectGetClass(dev, cls);
        IORegistryEntryCreateCFProperties(dev, &props, NULL, 0);
        printf("Driver:  %s", cls);
        for (NSString *k in [[(NSDictionary *)props allKeys] sortedArrayUsingSelector:@selector(compare:)])
            if ([k hasPrefix:@"IOGVA"] || [k hasPrefix:@"VRAM"]) {
                id val = [(NSDictionary *)props objectForKey:k];
                if ([val isKindOfClass:NSString.class] || [val isKindOfClass:NSNumber.class])
                    printf(", %s=%s", k.UTF8String, [val description].UTF8String);
                else
                    printf(", %s", k.UTF8String);
            }
        printf("\n");
        IOObjectRelease(dev);
    }

    dlopen("/System/Library/Frameworks/Metal.framework/Metal", RTLD_NOW);
    id (*allDevices)(void) = dlsym(RTLD_DEFAULT, "MTLCopyAllDevices");
    NSArray *metal = allDevices ? allDevices() : nil;
    printf("Metal:   %s", metal.count ? "" : "no device");
    for (id d in metal) printf("%s ", [[d valueForKey:@"name"] UTF8String]);
    printf("\n");
    fflush(stdout);

    if (@available(macOS 10.13, *))
        printf("VTIsHardwareDecodeSupported: H264 %s, HEVC %s\n",
               VTIsHardwareDecodeSupported(kCMVideoCodecType_H264) ? "yes" : "no",
               VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC) ? "yes" : "no");

    // Settings that can switch hardware decoding on or off
    for (NSString *domain in @[ @"com.apple.coremedia", @"com.apple.AppleGVA" ])
        for (NSString *k in [(id)CFPreferencesCopyKeyList((CFStringRef)domain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost) autorelease])
            if ([k.lowercaseString containsString:@"hardware"] || [k.lowercaseString containsString:@"gva"] || [k hasPrefix:@"VT"])
                printf("Setting: %s %s = %s\n", domain.UTF8String, k.UTF8String,
                       [[(id)CFPreferencesCopyAppValue((CFStringRef)k, (CFStringRef)domain) autorelease] description].UTF8String);

    printf("Video driver files:");
    int n = 0;
    NSString *ext = @"/System/Library/Extensions";
    for (NSString *f in [NSFileManager.defaultManager contentsOfDirectoryAtPath:ext error:NULL])
        if ([f containsString:@"VADriver"] || [f containsString:@"GVA"]) {
            printf("%s %s", n++ ? "," : "", f.UTF8String);
        }
    printf("%s\n", n ? "" : " none");
    fflush(stdout);

    OSStatus ls;
    NSArray *list = decoderList(&ls);
    printf("VTCopyVideoDecoderList: ");
    if (ls == 1) printf("not on this macOS\n");
    else printf("status %d, %lu entries (H.264 in full)\n", (int)ls, (unsigned long)list.count);
    int shown = 0;
    n = 0;
    for (NSDictionary *d in list) {
        if (isH264(d)) {
            NSString *all = [[d.description componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet]
                componentsJoinedByString:@" "];
            while ([all containsString:@"  "]) all = [all stringByReplacingOccurrencesOfString:@"  " withString:@" "];
            printf("  H.264 entry %d: %s\n", ++n, all.UTF8String);
        } else if (shown++ < 40) {
            NSString *i = decoderID(d);
            printf("  %s\n", i ? i.UTF8String : "(entry without an ID)");
        }
    }
    fflush(stdout);
}

// Can the HD 3000 (Sandy Bridge) video driver be loaded at all? Nothing in it is called.
static void printDriverLoad(void)
{
    NSString *dir = @"/System/Library/Extensions";
    for (NSString *f in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:NULL]) {
        if (![f containsString:@"HD3000"] || ![f containsString:@"VADriver"]) continue;
        NSString *exe = [NSBundle bundleWithPath:[dir stringByAppendingPathComponent:f]].executablePath;
        if (!exe) { printf("Loading %s: no program file inside\n", f.UTF8String); continue; }
        void *h = dlopen(exe.fileSystemRepresentation, RTLD_NOW | RTLD_LOCAL);
        printf("Loading %s: %s\n", f.UTF8String, h ? "ok" : dlerror());
    }
    fflush(stdout);
}

// ---------------------------------------------------------------- parent process

static NSMutableString *gReport;

// Paths and system messages could hold the user's name
static NSString *scrub(NSString *s)
{
    s = [s stringByReplacingOccurrencesOfString:NSHomeDirectory() withString:@"~"];
    char host[256] = "";
    gethostname(host, sizeof(host) - 1);
    NSString *shortHost = [@(host) componentsSeparatedByString:@"."].firstObject;
    for (NSString *w in @[ NSFullUserName(), NSUserName(), @(host), shortHost ? shortHost : @"" ])
        if (w.length > 2)
            s = [s stringByReplacingOccurrencesOfString:w withString:@"***" options:NSCaseInsensitiveSearch
                                                  range:NSMakeRange(0, s.length)];
    return s;
}

static void out(NSString *fmt, ...) NS_FORMAT_FUNCTION(1, 2);
static void out(NSString *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[[NSString alloc] initWithFormat:fmt arguments:ap] autorelease];
    va_end(ap);
    [gReport appendString:s];
    fputs(s.UTF8String, stdout);
    fflush(stdout);
}

typedef struct { pid_t pid; int fd; } Child;

static Child start(const char *path, char *const argv[])
{
    Child c = { 0, -1 };
    int p[2];
    if (pipe(p)) return c;
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, p[1], 1);
    posix_spawn_file_actions_adddup2(&fa, p[1], 2);
    posix_spawn_file_actions_addclose(&fa, p[1]);
    if (posix_spawn(&c.pid, path, &fa, NULL, argv, environ)) c.pid = 0;
    posix_spawn_file_actions_destroy(&fa);
    close(p[1]);
    c.fd = p[0];
    fcntl(c.fd, F_SETFL, O_NONBLOCK);
    return c;
}

// Reads until the child closes its output or the time is up. Returns true if it ended by itself.
static bool collect(Child c, NSMutableData *into, double seconds)
{
    double end = now() + seconds;
    char buf[8192];
    while (now() < end && into.length < 4u << 20) {
        struct pollfd pf = { c.fd, POLLIN, 0 };
        if (poll(&pf, 1, 100) <= 0) continue;
        ssize_t n = read(c.fd, buf, sizeof(buf));
        if (n == 0) return true;
        if (n > 0) [into appendBytes:buf length:(size_t)n];
        else if (errno != EAGAIN && errno != EINTR) return true;
    }
    return false;
}

// Never blocks: a process stuck inside a driver may not even be killable
static int finish(Child c, bool kill9)
{
    int status = 0;
    if (kill9) kill(c.pid, SIGKILL);
    for (int i = 0; i < 100; i++) {
        if (waitpid(c.pid, &status, WNOHANG) == c.pid) break;
        if (i == 50) kill(c.pid, SIGKILL);
        usleep(10000);
    }
    close(c.fd);
    return status;
}

static NSString *text(NSData *d)
{
    NSString *s = [[[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding] autorelease];
    return s ? s : [[[NSString alloc] initWithData:d encoding:NSISOLatin1StringEncoding] autorelease];
}

static char gSelf[4096];

static NSString *runSelf(const char *a, const char *b, double timeout, bool *ended, int *status)
{
    char *argv[] = { (char *)"vtprobe", (char *)a, (char *)b, NULL };
    Child c = start(gSelf, argv);
    NSMutableData *d = [NSMutableData data];
    if (!c.pid) { *ended = true; *status = -1; return @""; }
    *ended = collect(c, d, timeout);
    *status = finish(c, !*ended);
    return scrub(text(d));
}

enum { R_HW, R_HWMAYBE, R_VDA, R_SOFTWARE, R_BADPICTURE, R_NOFRAME, R_FAILED, R_CRASH, R_HANG, R_SKIP };
static const char *const kResult[] = { "HARDWARE", "HW?", "VDA OK", "software", "BAD PIC", "NO FRAME", "failed", "CRASH", "HANG", "skipped" };

typedef struct { int result, create; NSString *detail, *extra, *drivers; } Outcome;

static Outcome runAttempt(int index)
{
    char num[8];
    snprintf(num, sizeof(num), "%d", index);
    bool ended;
    int status;
    NSString *output = runSelf("--case", num, CASE_TIMEOUT, &ended, &status);

    Outcome o = { R_FAILED, 1, @"", @"", @"" };
    NSString *stage = @"start", *note = nil, *skip = nil;
    NSMutableArray *extra = [NSMutableArray array], *drivers = [NSMutableArray array];
    int fmtErr = 0, hwErr = 0, hw = -1, ms = -1;
    int sub = 0, cbs = 0, imgs = 0, cbStatus = 0, w = 0, h = 0, worst = -1, surf = 0;
    char pix[16] = "-";
    bool vda = false, decoded = false;
    for (NSString *l in [output componentsSeparatedByString:@"\n"]) {
        const char *s = l.UTF8String;
        if (!l.length) continue;
        if (*s != '@') { [extra addObject:l]; continue; }
        s++;
        if (!strncmp(s, "stage ", 6)) stage = @(s + 6);
        else if (!strncmp(s, "note ", 5)) note = @(s + 5);
        else if (!strncmp(s, "skip ", 5)) skip = @(s + 5);
        else if (!strncmp(s, "drv ", 4)) [drivers addObject:@(s + 4)];
        else if (!strcmp(s, "vda")) vda = true;
        else if (sscanf(s, "fmt %d", &fmtErr) == 1) {}
        else if (sscanf(s, "create %d", &o.create) == 1) {}
        else if (sscanf(s, "hw %d %d", &hwErr, &hw) == 2) {}
        else if (sscanf(s, "ms %d", &ms) == 1) {}
        else if (sscanf(s, "dec %d %d %d %d %15s %d %d %d %d", &sub, &cbs, &imgs, &cbStatus, pix, &w, &h, &worst, &surf) == 9)
            decoded = true;
    }
    int want = kSamples[gCases[index].sample].frames;
    NSMutableString *d = [NSMutableString string];
    if (skip) {
        o.result = R_SKIP;
        [d appendString:skip];
    } else {
        if (fmtErr) [d appendFormat:@"format description %d %s", fmtErr, statusName(fmtErr)];
        if (o.create == 0) [d appendString:@"created"];
        else if (o.create != 1) [d appendFormat:@"create %d %s", o.create, statusName(o.create)];
        if (hw >= 0) {
            if (hwErr) [d appendFormat:@", hw=? (%d %s)", hwErr, statusName(hwErr)];
            else [d appendFormat:@", hw=%s", hw ? "yes" : "no"];
        }
        if (decoded) {
            [d appendFormat:@", %d/%d frames, callback %d %s", imgs, want, cbStatus, statusName(cbStatus)];
            if (sub) [d appendFormat:@", decode %d %s", sub, statusName(sub)];
            if (imgs) [d appendFormat:@", %s %dx%d%s", pix, w, h, surf ? "" : " no IOSurface"];
            if (worst >= 0) [d appendFormat:@", picture %s", worst <= 6 ? "right" : "WRONG"];
            if (worst > 6) [d appendFormat:@" (off by %d)", worst];
            if (ms >= 0) [d appendFormat:@", %d ms", ms];
        }
        if (o.create == 0) {
            if (!decoded || imgs < want || cbStatus || sub) o.result = R_NOFRAME;
            else if (worst > 6) o.result = R_BADPICTURE;
            else if (vda) o.result = R_VDA;
            else if (hwErr && gCases[index].spec == SPEC_REQUIRE) o.result = R_HWMAYBE; // required, but not confirmed
            else o.result = hw == 1 && !hwErr ? R_HW : R_SOFTWARE;
        }
        if (!ended) {
            o.result = R_HANG;
            [d appendFormat:@"%sstopped after %.0f s during: %@", d.length ? ", " : "", CASE_TIMEOUT, stage];
        } else if (status) {
            o.result = R_CRASH;
            if (WIFSIGNALED(status)) [d appendFormat:@"%ssignal %d during: %@", d.length ? ", " : "", WTERMSIG(status), stage];
            else [d appendFormat:@"%sexit status %d during: %@", d.length ? ", " : "", status, stage];
        }
    }
    if (note) [d appendFormat:@" [%@]", note];
    o.detail = d;
    o.extra = [extra componentsJoinedByString:@"\n"];
    o.drivers = [drivers componentsJoinedByString:@", "];
    return o;
}

// The system log often names the reason behind a bare error number. Reading it
// live needs no password, but does need an administrator's account.
static void showSystemLog(void)
{
    const char *argv[] = { "log", "stream", "--level", "debug", "--predicate",
        "(process == \"vtprobe\" AND NOT (sender CONTAINS \"CoreFoundation\" OR sender CONTAINS \"Foundation\" "
        "OR sender BEGINSWITH \"libsystem\" OR sender BEGINSWITH \"libxpc\")) OR process CONTAINS[c] \"VTDecoder\" OR "
        "(process == \"kernel\" AND (eventMessage CONTAINS \"GVA\" OR eventMessage CONTAINS \"Gen6\"))", NULL };
    out(@"\nSYSTEM LOG during the baseline, a smaller stream and the old API\n");
    Child c = start("/usr/bin/log", (char *const *)argv);
    if (!c.pid) { out(@"  not available\n"); return; }
    NSMutableData *d = [NSMutableData data];
    bool ended = collect(c, d, 2.0);
    if (!ended) {
        int small = -1, vda = -1;
        for (int i = gNumCases - 1; i >= 0; i--) {
            if (gCases[i].vda) vda = i;
            else if (gCases[i].sample == sampleIndex("s640_main30") && gCases[i].attrs == A_FFMPEG) small = i;
        }
        const int which[3] = { 0, small, vda };
        for (int i = 0; i < 3; i++) {
            runAttempt(which[i]);
            collect(c, d, 0.3);
        }
        collect(c, d, 1.0);
        kill(c.pid, SIGINT);
        collect(c, d, 1.0);
    }
    finish(c, true);
    int shown = 0, more = 0;
    for (NSString *l in [scrub(text(d)) componentsSeparatedByString:@"\n"]) {
        if (!l.length || [l hasPrefix:@"Filtering the log"] || [l hasPrefix:@"Timestamp"]) continue;
        if (shown >= 100) { more++; continue; }
        out(@"  %@\n", l.length > 260 ? [l substringToIndex:260] : l);
        shown++;
    }
    if (more) out(@"  ... %d more lines\n", more);
    if (!shown) out(@"  nothing was logged\n");
}

static void usageSummary(const Outcome *r, const bool *ran)
{
    int count[R_SKIP + 1] = { 0 }, notRun = 0;
    for (int i = 0; i < gNumCases; i++) {
        if (ran[i]) count[r[i].result]++;
        else notRun++;
    }
    out(@"\nSUMMARY\n  ");
    for (int i = 0; i <= R_SKIP; i++)
        if (count[i]) out(@"%s: %d   ", kResult[i], count[i]);
    if (notRun) out(@"not run (time was up): %d", notRun);
    out(@"\n  Pheme's own request: %s (%@)\n", kResult[r[0].result], r[0].detail);
    if (count[R_HW]) {
        out(@"  Decoded by the hardware through VideoToolbox:\n");
        for (int i = 0; i < gNumCases; i++)
            if (ran[i] && r[i].result == R_HW) out(@"    %2d %s: %s\n", i + 1, gCases[i].group, gCases[i].name);
    } else {
        out(@"  No request was decoded by the hardware through VideoToolbox.\n");
    }
    if (count[R_HWMAYBE]) out(@"  \"HW?\": decoded with hardware required, but the system would not confirm it.\n");
    if (count[R_VDA]) out(@"  The old VDA API did decode.\n");
    if (!count[R_HW] && !count[R_HWMAYBE] && !count[R_VDA] && count[R_SOFTWARE])
        out(@"  Only software decoding worked.\n");
}

static int validateSamples(void)
{
    int bad = 0;
    gNumCases = 0;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        Case *c = add("SAMPLES", kSamples[i].desc);
        c->sample = i;
        c->spec = SPEC_NONE;
        c->attrs = A_PIX;
    }
    for (int i = 0; i < gNumCases; i++) {
        // The child rebuilds its own table, so tell it which one
        setenv("VTPROBE_VALIDATE", "1", 1);
        Outcome o = runAttempt(i);
        printf("%-36s %-9s %s\n", gCases[i].name, kResult[o.result], o.detail.UTF8String);
        if (o.result != R_HW && o.result != R_SOFTWARE) bad++;
    }
    printf("%d of %d streams decode to the right picture\n", gNumCases - bad, gNumCases);
    return bad != 0;
}

int main(int argc, const char **argv)
{
    @autoreleasepool {
        if (argc == 3 && !strcmp(argv[1], "--case")) {
            if (getenv("VTPROBE_VALIDATE")) {
                Case *c = add("SAMPLES", "");
                c->sample = atoi(argv[2]);
                c->spec = SPEC_NONE;
                c->attrs = A_PIX;
                if (c->sample < 0 || c->sample >= NUM_SAMPLES) return 2;
                runCase(c);
            } else {
                buildCases();
                int i = atoi(argv[2]);
                if (i < 0 || i >= gNumCases) return 2;
                runCase(&gCases[i]);
            }
            fflush(stdout);
            _exit(0);
        }
        if (argc >= 2 && !strcmp(argv[1], "--info")) { printInfo(); _exit(0); }
        if (argc >= 2 && !strcmp(argv[1], "--driver")) { printDriverLoad(); _exit(0); }

        uint32_t size = sizeof(gSelf);
        if (_NSGetExecutablePath(gSelf, &size)) return 2;
        if (argc >= 2 && !strcmp(argv[1], "--validate-samples")) return validateSamples();

        double begin = now();
        gReport = [[NSMutableString alloc] init];
        buildCases();
        out(@"vtprobe 1 - video decoder test. This takes about a minute.\n\n");

        bool ended;
        int status;
        out(@"%@", runSelf("--info", NULL, 10, &ended, &status));
        if (!ended || status) out(@"(this part stopped early: %s)\n", ended ? "crash" : "time limit");
        NSString *drv = runSelf("--driver", NULL, 5, &ended, &status);
        out(@"%@", drv.length ? drv : @"");
        if (!ended || status) out(@"(loading the HD 3000 driver: %s)\n", ended ? "crash" : "time limit");

        Outcome *r = calloc((size_t)gNumCases, sizeof(*r));
        bool *ran = calloc((size_t)gNumCases, sizeof(*ran));
        NSMutableString *extras = [NSMutableString string];
        NSString *lastExtra = nil, *lastDrivers = nil;
        const char *group = "";
        out(@"\nUnless stated otherwise each test uses Pheme's test frame (1280x720 High 3.2),\n"
             "requires hardware, and differs from the baseline in the one point named.\n");
        for (int i = 0; i < gNumCases; i++) {
            if (now() - begin > TOTAL_TIME - 7) continue; // 7 s are for the system log
            if (strcmp(group, gCases[i].group)) out(@"\n%s\n", group = gCases[i].group);
            r[i] = runAttempt(i);
            ran[i] = true;
            out(@"%2d %-36s %-9s %@\n", i + 1, gCases[i].name, kResult[r[i].result], r[i].detail);
            if (r[i].drivers.length && ![r[i].drivers isEqual:lastDrivers])
                [extras appendFormat:@"  test %d loaded: %@\n", i + 1, lastDrivers = r[i].drivers];
            if (r[i].extra.length && ![r[i].extra isEqual:lastExtra]) {
                lastExtra = r[i].extra;
                [extras appendFormat:@"  test %d printed: %@\n", i + 1,
                    lastExtra.length > 600 ? [lastExtra substringToIndex:600] : lastExtra];
            }
        }
        out(@"\nVIDEO DRIVERS LOADED, MESSAGES PRINTED BY THE SYSTEM (changes only)\n%@",
            extras.length ? extras : @"  none\n");
        showSystemLog();
        usageSummary(r, ran);
        out(@"\nTook %.0f seconds.\n", now() - begin);

        NSString *file = [NSHomeDirectory() stringByAppendingPathComponent:@"Desktop/vtprobe-result.txt"];
        if ([gReport writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:NULL])
            printf("\nFinished. The result is on the Desktop: vtprobe-result.txt\n");
        else
            printf("\nFinished, but the file could not be written to the Desktop.\n"
                   "Please select all text in this window, copy it and send that.\n");
    }
    return 0;
}

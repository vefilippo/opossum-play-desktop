#include "macgraphics.h"

#import <Metal/Metal.h>

bool macHasMetal()
{
    // Built without ARC, and MTLCreateSystemDefaultDevice() returns a retained object
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    const bool present = device != nil;
    [device release];
    return present;
}

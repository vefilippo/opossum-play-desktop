#include "macfloat.h"

#include <QWindow>

#import <AppKit/AppKit.h>

void macFloatOverFullScreen(QWindow* window)
{
    NSWindow* nativeWindow = [(__bridge NSView*)reinterpret_cast<void*>(window->winId()) window];

    // A window can't have both behaviours
    nativeWindow.collectionBehavior = (nativeWindow.collectionBehavior & ~NSWindowCollectionBehaviorFullScreenPrimary)
            | NSWindowCollectionBehaviorFullScreenAuxiliary;
    nativeWindow.hidesOnDeactivate = NO;
}

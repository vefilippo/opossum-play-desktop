#include "macfloat.h"

#include <QWindow>

#import <AppKit/AppKit.h>

void macFloatOverFullScreen(QWindow* window)
{
    NSWindow* nativeWindow = [(__bridge NSView*)reinterpret_cast<void*>(window->winId()) window];

    // A window can't be both primary and auxiliary, or both on all spaces and moving to the active one.
    // On all spaces, because the stream changes space when full screen is switched from the menu.
    nativeWindow.collectionBehavior = (nativeWindow.collectionBehavior
                                       & ~(NSWindowCollectionBehaviorFullScreenPrimary
                                           | NSWindowCollectionBehaviorMoveToActiveSpace))
            | NSWindowCollectionBehaviorFullScreenAuxiliary
            | NSWindowCollectionBehaviorCanJoinAllSpaces;

    // Full screen without a space of its own ("Fullscreen" in Settings) puts SDL's window at the shielding level
    nativeWindow.level = CGShieldingWindowLevel() + 1;
    nativeWindow.hidesOnDeactivate = NO;
}

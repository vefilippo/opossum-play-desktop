#pragma once

class QWindow;

// Lets the window appear over another window's full screen space, and stay visible when the app isn't
// the active one. The native window must exist already.
void macFloatOverFullScreen(QWindow* window);

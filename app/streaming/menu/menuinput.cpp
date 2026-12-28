#include "menuinput.h"

static bool hasShortcutModifiers(const SDL_KeyboardEvent& event)
{
    return (event.keysym.mod & KMOD_CTRL) && (event.keysym.mod & KMOD_ALT) && (event.keysym.mod & KMOD_SHIFT);
}

bool isHeldBackByMenu(const SDL_Event& event)
{
    switch (event.type) {
    case SDL_KEYDOWN:
        // Without a window, the key was pressed in the menu, which handles it itself. SDL reports those
        // too on macOS, so the shortcut would act twice.
        if (event.key.windowID == 0) {
            return true;
        }
        // Our own shortcuts go on to the input handler: the menu's goes back one level
        return !hasShortcutModifiers(event.key);
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEMOTION:
    case SDL_MOUSEWHEEL:
    case SDL_FINGERDOWN:
    case SDL_FINGERMOTION:
    case SDL_FINGERUP:
#if SDL_VERSION_ATLEAST(2, 0, 14)
    case SDL_CONTROLLERSENSORUPDATE:
    case SDL_CONTROLLERTOUCHPADDOWN:
    case SDL_CONTROLLERTOUCHPADMOTION:
#endif
        return true;
    default:
        return false;
    }
}

bool isMenuShortcut(const SDL_KeyboardEvent& event)
{
    return hasShortcutModifiers(event) &&
           (event.keysym.sym == SDLK_BACKSLASH || event.keysym.scancode == SDL_SCANCODE_BACKSLASH);
}

int buttonsForGame(int buttons, int& heldThroughMenu)
{
    heldThroughMenu &= buttons;
    return buttons & ~heldThroughMenu;
}

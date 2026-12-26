// THROWAWAY harness: an SDL window whose event loop owns the main thread, exactly like
// Session::execInternal, with the trial window on top. Usage: filestrial windowed|desktop|exclusive [seconds]
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QScreen>
#include "filestrial.h"
#ifdef Q_OS_WIN32
#include <windows.h>
#endif

int main(int argc, char** argv)
{
    QString mode = argc > 1 ? argv[1] : "windowed";
    Uint32 seconds = argc > 2 ? atoi(argv[2]) : 12;
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");
    SDL_SetMainReady();
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) { qWarning("%s", SDL_GetError()); return 2; }
    SDL_Window* w = SDL_CreateWindow("stream stand-in", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     1000, 700, SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE);
    if (mode == "desktop") SDL_SetWindowFullscreen(w, SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (mode == "exclusive") {
        SDL_DisplayMode dm;
        SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(w), &dm);
        SDL_SetWindowDisplayMode(w, &dm);
        SDL_SetWindowFullscreen(w, SDL_WINDOW_FULLSCREEN);
    }
    FilesTrial trial;
    Uint32 start = SDL_GetTicks();
    bool opened = false, checked = false;
    int keysToStream = 0;
    while (SDL_GetTicks() - start < seconds * 1000) {
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 1000)) {
            if (e.type == SDL_KEYDOWN) keysToStream++;
            if (e.type == SDL_QUIT) break;
        }
        if (!opened && SDL_GetTicks() - start > 1000) {
            int x, y, cw, ch;
            SDL_GetWindowPosition(w, &x, &y);
            SDL_GetWindowSize(w, &cw, &ch);
            trial.open(x, y, cw, ch);
            opened = true;
        }
        if (!checked && SDL_GetTicks() - start > 4000) {
            checked = true;
            bool top = false, front = trial.view()->isActive();
#ifdef Q_OS_WIN32
            HWND h = (HWND)trial.view()->winId();
            RECT r; GetWindowRect(h, &r);
            HWND at = GetAncestor(WindowFromPoint({(r.left + r.right) / 2, (r.top + r.bottom) / 2}), GA_ROOT);
            top = at == h;
#endif
            qInfo("CHECK mode=%s trialOnTop=%d trialActive=%d streamMinimized=%d", qPrintable(mode), top, front,
                  !!(SDL_GetWindowFlags(w) & SDL_WINDOW_MINIMIZED));
        }
    }
    qInfo("DONE mode=%s keysToStream=%d", qPrintable(mode), keysToStream);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
}

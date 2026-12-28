#pragma once

#include "SDL_compat.h"

// What the session does with SDL's input while the stream menu is open. Decisions only, without SDL's
// state, so that the tests can make them too.

// True for input that must not reach the game, nor the input handler, while the menu is open: presses
// without Ctrl+Alt+Shift, mouse presses, motion and wheel, every finger event, controller touchpad presses
// and motion, and the controller's sensors. Key and mouse button releases pass: the input handler sends
// them only if the host got the press, and that way nothing stays held on the host. A finger lifted stays
// with the menu: the input handler cancelled the touches when the menu opened, and ignores a finger it
// didn't see go down. Controller buttons and axes pass too: the input handler tracks them without sending
// them while the menu is open.
bool isHeldBackByMenu(const SDL_Event& event);

// Ctrl+Alt+Shift+Backslash, by the symbol or by the key where a US keyboard has the backslash, as
// SdlInputHandler finds it. Pressed or let go.
bool isMenuShortcut(const SDL_KeyboardEvent& event);

// The controller buttons to send to the game, of those held now. heldThroughMenu has the buttons held
// when the menu closed: they reach the game only once let go and pressed again, else the first one let go
// would send the others as new presses. The ones let go leave it.
int buttonsForGame(int buttons, int& heldThroughMenu);

#pragma once
// gbarecomp asks SDL for the app folder in a function this pack does not use.
static inline const char *SDL_AndroidGetInternalStoragePath() { return nullptr; }

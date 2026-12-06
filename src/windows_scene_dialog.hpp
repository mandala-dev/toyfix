#pragma once

#include <SDL3/SDL.h>

void openWindowsSceneDialog(SDL_Window* window, bool allowImport,
                            SDL_DialogFileCallback callback, void* userdata);

// TrueLimit for Unreal Engine. MIT License. Copyright (c) 2026 Brekem.
#include "Modules/ModuleManager.h"

// The single implementation of truelimit.h, with Windows types wrapped the way Unreal expects.
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#endif
#define TRUELIMIT_IMPLEMENTATION
#include "truelimit.h"
#if PLATFORM_WINDOWS
#include "Windows/HideWindowsPlatformTypes.h"
#endif

IMPLEMENT_MODULE(FDefaultModuleImpl, TrueLimit)

#pragma once

// Install once, before SDL and the application's worker threads start.
void installWindowsCrashReporter() noexcept;

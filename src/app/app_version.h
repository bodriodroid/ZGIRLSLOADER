// app_version.h - the version the loader shows (the splash).  android/app/build.gradle (versionName) carries the same string.
#pragma once

namespace zengine {
// the product name: Android is ZGirlsMobile; the PC / Linux / R36H / console builds are ZGirlsLoader
#ifdef __ANDROID__
inline constexpr const char* kAppName = "ZGirlsMobile";
#else
inline constexpr const char* kAppName = "ZGirlsLoader";
#endif
inline constexpr const char* kAppVersion = "0.0.0.4-Dev";   // 1.0.0.0 will be the main release; until then 0.0.0.N-Dev, no dates in the name
}

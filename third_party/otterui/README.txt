OtterUI runtime (vendored, MIT)
===============================

What it is: the OtterUI 1.3.6.3 runtime API (the engine Skullgirls draws its .gbs UI scenes with), (c) 2013 Lloyd Tullues, MIT - see LICENSE.txt.
Where it comes from: https://github.com/ppiecuch/OtterUI (folder API/), commit 07149c970adaaa8c7696efa9ad7a92137f0a4557.
  inc/   = API/inc  (public headers)
  src/   = API/src  (the runtime), unchanged, with these omissions:
           utf8proc/utf8proc.cpp and utf8proc/utf8proc_data.cpp.  The runtime only calls utf8proc_iterate and utf8proc_encode_char; the Unicode
           normalisation tables (utf8proc_data.cpp, ~1.1 MB of source, ~450 KB of binary) are not needed.  src/otter/utf8proc_lite.cpp carries the
           few functions that are used, copied unchanged from utf8proc.cpp (utf8proc 1.1.5, (c) 2009 Public Software Group e. V., MIT).
           tests/test_otter_utf8.cpp checks them.
Not vendored: the editor, the sample app, the documentation, the platform back-ends (the app brings its own SDL renderer, see src/otter/).

How the app uses it: src/otter/otter_host.{h,cpp} implements the runtime's IRenderer / ISoundSystem on SDL; CMake option ZDROID_OTTERUI (ON by
default) builds it.  Nothing here ships game content: the scenes and textures are read from the folders the user mounted.

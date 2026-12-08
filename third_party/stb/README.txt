stb_image.h - single-header image loader by Sean Barrett (nothings/stb)

  version : v2.34
  commit  : 6b5799bae8a1fe3792691ef4b72ae26434c3e799
  source  : https://github.com/nothings/stb
  license : MIT or public domain (the user's choice) - see LICENSE in this folder

The file is the upstream stb_image.h, unmodified.  It is compiled in exactly one place, src/core/stb_impl.cpp, with
STBI_NO_STDIO, STBI_NO_LINEAR, STBI_NO_HDR, STBI_NO_PIC and STBI_MAX_DIMENSIONS=16384 (Radiance .hdr and Softimage .pic are left out).
It is used through src/core/image_any.h (decodeImageAny), never directly.

Security: stb_image is not meant for hostile files (its own header says so).  The app only feeds it images the player put in their own
folders or packs; image_any.cpp checks the size with stbi_info_from_memory before decoding and refuses anything above 16384 x 16384
or 64 Mpixels.

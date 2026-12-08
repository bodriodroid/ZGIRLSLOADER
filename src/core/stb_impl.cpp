// stb_impl.cpp - the one translation unit that holds the stb_image implementation (third_party/stb/stb_image.h, v2.34).
// Compiled without warnings (CMakeLists.txt); everything the app needs from it goes through image_any.h.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO          // images come from memory (the Vfs / vault read them)
#define STBI_NO_LINEAR         // no float conversion
#define STBI_NO_HDR            // .hdr (Radiance) is not a texture format of the game
#define STBI_NO_PIC            // Softimage PIC
#define STBI_MAX_DIMENSIONS 16384
#include "stb/stb_image.h"

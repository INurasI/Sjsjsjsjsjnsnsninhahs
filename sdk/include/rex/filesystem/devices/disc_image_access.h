// How a disc image is read: mapped into memory, or with pread.
#pragma once

#include <rex/platform.h>

// iOS cannot map a large image (sandbox address-space limit). Android storage providers
// (SAF/FUSE) can hand over a descriptor that refuses mmap, which failed with "Disc image
// could not be mapped" on a TECNO KL4 when the image was picked through the system picker.
// Both platforms therefore read the image with pread.
#if REX_PLATFORM_IOS || REX_PLATFORM_ANDROID
#define REX_DISC_IMAGE_PREAD 1
#else
#define REX_DISC_IMAGE_PREAD 0
#endif

#include "minininjas_gpu.h"

// The query uses EGL and OpenGL ES, which only exist on Android. The port is
// an Android port, but the file is compiled by the SDK's own host builds too,
// where it simply reports an unknown GPU.
#if defined(__ANDROID__)
#define MINININJAS_HAVE_GLES 1
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#else
#define MINININJAS_HAVE_GLES 0
// The query is not compiled without OpenGL ES, but the helper that reads a
// GL string is, so it needs the two types it mentions.
using GLenum = unsigned int;
using GLubyte = unsigned char;
#endif

#include <algorithm>
#include <cctype>
#include <mutex>

namespace minininjas::gpu {
namespace {

std::string Lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

std::string GlString(GLenum name) {
#if MINININJAS_HAVE_GLES
  const GLubyte* value = glGetString(name);
  return value ? reinterpret_cast<const char*>(value) : std::string();
#else
  (void)name;
  return {};
#endif
}

Vendor Classify(const std::string& renderer, const std::string& vendor, bool* software) {
  const auto text = Lower(renderer + " " + vendor);
  *software = text.find("swiftshader") != std::string::npos ||
              text.find("llvmpipe") != std::string::npos ||
              text.find("software") != std::string::npos ||
              text.find("android emulator") != std::string::npos;
  if (*software) {
    return Vendor::kOther;
  }
  if (text.find("adreno") != std::string::npos) {
    return Vendor::kAdreno;
  }
  // "Maleoon" is Huawei's own GPU (Kirin 9000 and later); it behaves like
  // the Mali it replaced, but it is not an Arm part.
  if (text.find("mali") != std::string::npos || text.find("immortalis") != std::string::npos) {
    return Vendor::kMali;
  }
  if (text.find("maleoon") != std::string::npos || text.find("helio") != std::string::npos ||
      text.find("kirin") != std::string::npos || text.find("hisilicon") != std::string::npos) {
    return Vendor::kHelio;
  }
  return Vendor::kOther;
}

const char* ProfileName(Vendor vendor) {
  switch (vendor) {
    case Vendor::kAdreno:
      return "adreno";
    case Vendor::kMali:
      return "mali";
    case Vendor::kHelio:
      return "helio";
    default:
      return "generic";
  }
}

Info Query() {
  Info info;

#if !MINININJAS_HAVE_GLES
  return info;
#else
  // The display is shared by the whole process on Android: the SDK's own GLES
  // provider never calls eglTerminate for the same reason, so this must not
  // either.
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (display == EGL_NO_DISPLAY) {
    return info;
  }
  EGLint major = 0;
  EGLint minor = 0;
  if (eglInitialize(display, &major, &minor) != EGL_TRUE) {
    return info;
  }

  const EGLint config_attributes[] = {EGL_SURFACE_TYPE,
                                      EGL_PBUFFER_BIT,
                                      EGL_RENDERABLE_TYPE,
                                      EGL_OPENGL_ES3_BIT,
                                      EGL_RED_SIZE,
                                      8,
                                      EGL_GREEN_SIZE,
                                      8,
                                      EGL_BLUE_SIZE,
                                      8,
                                      EGL_ALPHA_SIZE,
                                      8,
                                      EGL_NONE};
  EGLConfig config = nullptr;
  EGLint config_count = 0;
  if (eglChooseConfig(display, config_attributes, &config, 1, &config_count) == EGL_TRUE &&
      config_count > 0) {
    const EGLint pbuffer_attributes[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(display, config, pbuffer_attributes);
    const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
    if (surface != EGL_NO_SURFACE && context != EGL_NO_CONTEXT &&
        eglMakeCurrent(display, surface, surface, context) == EGL_TRUE) {
      info.renderer = GlString(GL_RENDERER);
      info.vendor = GlString(GL_VENDOR);
      info.version = GlString(GL_VERSION);
      eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (context != EGL_NO_CONTEXT) {
      eglDestroyContext(display, context);
    }
    if (surface != EGL_NO_SURFACE) {
      eglDestroySurface(display, surface);
    }
  }

  if (!info.renderer.empty()) {
    info.vendor_id = Classify(info.renderer, info.vendor, &info.software);
    info.profile = ProfileName(info.vendor_id);
  }
  return info;
#endif
}

std::once_flag g_once;
Info g_info;

}  // namespace

const Info& Detect() {
  std::call_once(g_once, []() { g_info = Query(); });
  return g_info;
}

std::string Describe() {
  const auto& info = Detect();
  if (info.renderer.empty()) {
    return "Unknown GPU";
  }
  std::string text = info.renderer;
  if (!info.vendor.empty()) {
    text += " (" + info.vendor + ")";
  }
  text += " - " + info.profile + " profile";
  if (info.software) {
    text += " - SOFTWARE RENDERER";
  }
  return text;
}

}  // namespace minininjas::gpu

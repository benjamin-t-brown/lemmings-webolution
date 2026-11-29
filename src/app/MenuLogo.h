#pragma once

#include "assets/Bitmap.h"

namespace webo::app {

/// Rewrites the decoded 640x480 MAIN_LOGO.BMP backdrop in place so the subtitle
/// reads WEBOLUTION instead of REVOLUTION, synthesizing W and B at load time
/// from the installed letterforms and surrounding background.
void rewriteMenuLogo(Image& logo);

}  // namespace webo::app

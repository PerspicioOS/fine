#pragma once

#include <QImage>
#include <QIODevice>
#include <atomic>

namespace ThumbnailDecode {
// Return handled=false for PNGs that require the full Qt decoder (for
// example interlaced or colour-profile/orientation metadata). On corrupt
// files/cancellation handled=true with a null image. All reads use the
// caller's already validated, pinned regular file descriptor.
struct PngResult { QImage image; bool handled = false; };
PngResult pngThumbnail(QIODevice &device, QSize source, QSize target,
                       const std::atomic_bool &cancel);
}

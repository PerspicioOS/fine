#include "pngthumbnail.h"

#include <QColorSpace>
#include <QVector>
#include <png.h>
#include <memory>

namespace ThumbnailDecode {
namespace {
struct Span { int first, last, firstWeight, lastWeight; };
struct Sums { quint64 r=0, g=0, b=0, a=0; };
struct Buffers {
    QByteArray row;
    QVector<Span> spans;
    QVector<Sums> horizontal, vertical;
    QImage image;
    bool warned=false;
};
void pngError(png_structp png, png_const_charp)
{
    png_longjmp(png, 1);
}
void pngWarning(png_structp png, png_const_charp)
{
    static_cast<Buffers *>(png_get_error_ptr(png))->warned=true;
}
void readBytes(png_structp png, png_bytep data, png_size_t size)
{
    auto *device=static_cast<QIODevice *>(png_get_io_ptr(png));
    if (device->read(reinterpret_cast<char *>(data), qint64(size)) != qint64(size))
        png_error(png, "truncated PNG");
}
inline void add(Sums &s, const unsigned char *p, int weight, bool alpha)
{
    if (alpha) {
        const QRgb v=qPremultiply(qRgba(p[0],p[1],p[2],p[3]));
        s.r+=quint64(qRed(v))*weight; s.g+=quint64(qGreen(v))*weight;
        s.b+=quint64(qBlue(v))*weight; s.a+=quint64(qAlpha(v))*weight;
    } else {
        s.r+=quint64(p[0])*weight; s.g+=quint64(p[1])*weight;
        s.b+=quint64(p[2])*weight;
    }
}
bool advancedMetadata(png_structp png, png_infop info)
{
    // Keep Qt's existing orientation and colour-management behaviour for
    // profiles/metadata we do not reproduce in this small scanline decoder.
    if (png_get_valid(png,info,PNG_INFO_iCCP)) return true;
#ifdef PNG_eXIf_SUPPORTED
    if (png_get_valid(png,info,PNG_INFO_eXIf)) return true;
#endif
    return !png_get_valid(png,info,PNG_INFO_sRGB)
        && (png_get_valid(png,info,PNG_INFO_gAMA) || png_get_valid(png,info,PNG_INFO_cHRM));
}
}
PngResult pngThumbnail(QIODevice &device, QSize source, QSize target,
                       const std::atomic_bool &cancel)
{
    const int w=source.width(), h=source.height(), dw=target.width(), dh=target.height();
    // The caller checks the file/pixel budgets. Limit the row allocation
    // here as well and use the normal Qt decoder for small or unusual sizes.
    if (w<=0 || h<=0 || dw<=0 || dh<=0 || dw>256 || dh>256 ||
        w>65536 || h>65536 || qint64(w)*h>16LL*1024*1024 || w<dw*2 || h<dh*2)
        return {};
    if (cancel.load()) return {{},true};
    if (!device.seek(0)) return {};
    // All C++ storage is established before setjmp. No object with a
    // non-trivial destructor is created across a libpng longjmp.
    const auto buffers=std::make_unique<Buffers>();
    buffers->row.resize(w*4);
    buffers->spans.resize(dw);
    buffers->horizontal.resize(dw);
    buffers->vertical.resize(dw);
    buffers->image=QImage(dw,dh,QImage::Format_ARGB32_Premultiplied);
    if (buffers->image.isNull()) return {{},true};
    for (int x=0;x<dw;++x) {
        const int left=x*w, right=(x+1)*w;
        const int first=left/dw, last=(right-1)/dw;
        buffers->spans[x]={first,last,(first+1)*dw-left,right-last*dw};
    }
    png_structp png=png_create_read_struct(PNG_LIBPNG_VER_STRING,buffers.get(),pngError,pngWarning);
    if (!png) return {{},true};
    png_infop info=png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png,nullptr,nullptr); return {{},true}; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png,&info,nullptr);
        return {{},true};
    }
    png_set_user_limits(png,w,h);
    png_set_chunk_malloc_max(png,1024*1024);
    png_set_chunk_cache_max(png,128);
    png_set_read_fn(png,&device,readBytes);
    png_read_info(png,info);
    const int depth=png_get_bit_depth(png,info), color=png_get_color_type(png,info);
    if (int(png_get_image_width(png,info))!=w || int(png_get_image_height(png,info))!=h ||
        png_get_interlace_type(png,info)!=PNG_INTERLACE_NONE || depth==16 ||
        buffers->warned || advancedMetadata(png,info)) {
        png_destroy_read_struct(&png,&info,nullptr);
        return {};
    }
    const bool srgb=png_get_valid(png,info,PNG_INFO_sRGB);
    const bool transparent=png_get_valid(png,info,PNG_INFO_tRNS);
    const bool alpha=(color & PNG_COLOR_MASK_ALPHA) || transparent;
    if (color==PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color==PNG_COLOR_TYPE_GRAY && depth<8) png_set_expand_gray_1_2_4_to_8(png);
    if (transparent) png_set_tRNS_to_alpha(png);
    if (color==PNG_COLOR_TYPE_GRAY || color==PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    if (!alpha) png_set_add_alpha(png,0xff,PNG_FILLER_AFTER);
    png_read_update_info(png,info);
    if (png_get_rowbytes(png,info)!=png_size_t(w)*4) png_error(png,"unexpected row size");

    // Exact area averaging in premultiplied RGBA. Integer overlap weights
    // preserve detail/alpha and avoid nearest-neighbour aliasing. Only one
    // source row and two output-width accumulator arrays are retained.
    const quint64 divisor=quint64(w)*h;
    int outY=0;
    for (int y=0;y<h;++y) {
        if (cancel.load()) {
            png_destroy_read_struct(&png,&info,nullptr);
            return {{},true};
        }
        auto *row=reinterpret_cast<unsigned char *>(buffers->row.data());
        png_read_row(png,row,nullptr);
        for (int x=0;x<dw;++x) {
            const auto span=buffers->spans[x];
            Sums edges{}, inside{};
            add(edges,row+4*span.first,span.firstWeight,alpha);
            for (int sx=span.first+1;sx<span.last;++sx)
                add(inside,row+4*sx,1,alpha);
            add(edges,row+4*span.last,span.lastWeight,alpha);
            edges.r+=inside.r*dw; edges.g+=inside.g*dw; edges.b+=inside.b*dw;
            edges.a=alpha ? edges.a+inside.a*dw : quint64(255)*w;
            buffers->horizontal[x]=edges;
        }
        int start=y*dh, end=(y+1)*dh;
        while (start<end) {
            const int boundary=(outY+1)*h;
            const int weight=qMin(end,boundary)-start;
            for (int x=0;x<dw;++x) {
                const auto a=buffers->horizontal[x];
                auto &b=buffers->vertical[x];
                b.r+=a.r*weight; b.g+=a.g*weight; b.b+=a.b*weight; b.a+=a.a*weight;
            }
            start+=weight;
            if (start==boundary) {
                auto *line=reinterpret_cast<QRgb *>(buffers->image.scanLine(outY++));
                for (int x=0;x<dw;++x) {
                    auto &b=buffers->vertical[x];
                    line[x]=qRgba((b.r+divisor/2)/divisor,(b.g+divisor/2)/divisor,
                                  (b.b+divisor/2)/divisor,(b.a+divisor/2)/divisor);
                    b={};
                }
            }
        }
    }
    png_read_end(png,info);
    const bool advanced=buffers->warned || advancedMetadata(png,info);
    png_destroy_read_struct(&png,&info,nullptr);
    if (advanced) return {};
    if (srgb) buffers->image.setColorSpace(QColorSpace::SRgb);
    return {buffers->image,true};
}
}

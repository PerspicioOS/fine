#include "thumbnails.h"
#include "pngthumbnail.h"
#include <QImageIOHandler>

#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QMutexLocker>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <QSet>
#include <QTimer>
#include <fcntl.h>
#include <future>
#include <sys/stat.h>
#include <unistd.h>

namespace {
bool sameFile(const struct stat &a, const struct stat &b)
{
    return S_ISREG(b.st_mode) && a.st_dev == b.st_dev && a.st_ino == b.st_ino
        && a.st_size == b.st_size && a.st_mtim.tv_sec == b.st_mtim.tv_sec
        && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec && a.st_ctim.tv_sec == b.st_ctim.tv_sec
        && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
}
QString fileKey(const QString &path, const struct stat &st)
{
    // NUL cannot occur in a local pathname.
    return path + QChar(0) + QStringLiteral("%1:%2:%3:%4:%5:%6:%7")
        .arg(qulonglong(st.st_dev)).arg(qulonglong(st.st_ino)).arg(qlonglong(st.st_size))
        .arg(qlonglong(st.st_mtim.tv_sec)).arg(qlonglong(st.st_mtim.tv_nsec))
        .arg(qlonglong(st.st_ctim.tv_sec)).arg(qlonglong(st.st_ctim.tv_nsec));
}
bool currentFile(const QString &path, const struct stat &expected)
{
    struct stat current{};
    return ::lstat(QFile::encodeName(path).constData(), &current) == 0 && sameFile(expected, current);
}
}

struct ThumbnailService::Result {
    QImage image;
    struct stat identity{};
    bool regular = false;
};

ThumbnailService::ThumbnailService(QObject *parent) : QObject(parent)
{
    // Two workers for small/native-scaled/streamed images preserve
    // visible preview throughput. A single temporary worker handles large
    // full-buffer fallbacks, so two full-size buffers never coexist.
    m_pool.setMaxThreadCount(2);
    m_pool.setExpiryTimeout(500);
    m_fullDecodePool.setMaxThreadCount(1);
    m_fullDecodePool.setExpiryTimeout(500);
    m_idleReclaim.setSingleShot(true);
    m_idleReclaim.setInterval(250);
    connect(&m_idleReclaim, &QTimer::timeout, this, &ThumbnailService::reclaimWhenIdle);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, this, &ThumbnailService::invalidate);
}

ThumbnailService::~ThumbnailService()
{
    m_stopping = true;
    m_idleReclaim.stop();
    for (const auto &r : std::as_const(m_requests)) r.cancel->store(true);
    m_queue.clear();
    m_pool.clear();
    m_pool.waitForDone();
    m_fullDecodePool.waitForDone();
}

qsizetype ThumbnailService::cacheCostKiB() const
{
    QMutexLocker lock(&m_lock);
    return (m_cache.totalCost() + 1023) / 1024;
}

void ThumbnailService::release(ThumbnailItem *item)
{
    auto it = m_requests.find(item);
    if (it == m_requests.end()) return;
    const QString path = it->path;
    it->cancel->store(true);
    m_requests.erase(it);
    m_queue.removeAll(item);
    for (const auto &r : std::as_const(m_requests))
        if (r.path == path) return;
    if (m_watch.files().contains(path)) m_watch.removePath(path);
    scheduleReclaim();
}

void ThumbnailService::request(ThumbnailItem *item, const QString &path, int side, int retry)
{
    release(item);
    item->assign({});
    if (m_stopping || !m_enabled || path.isEmpty() || !QDir::isAbsolutePath(path)
        || path.contains(QChar(0)) || m_queue.size() >= maxPending
        || m_requests.size() >= maxPending + 2) return;
    m_idleReclaim.stop();
    m_requests.insert(item, {path, qBound(16, side, 256), retry, ++m_serial,
                            std::make_shared<std::atomic_bool>(false)});
    m_queue.append(item);
    dispatch();
}

void ThumbnailService::dispatch()
{
    while (!m_stopping && m_running < 2 && !m_queue.isEmpty()) {
        auto *item = m_queue.takeFirst();
        const auto it = m_requests.constFind(item);
        if (it == m_requests.cend()) continue;
        const Request request = it.value();
        ++m_running;
        // No UI object is dereferenced by the worker. The serial protects
        // against recycled delegate addresses and stale replies.
        m_pool.start([this, item, request] {
            auto result = decode(request);
            QMetaObject::invokeMethod(this, [this, item, request, result = std::move(result)]() mutable {
                complete(item, request, std::move(result));
            }, Qt::QueuedConnection);
        });
    }
}

ThumbnailService::Result ThumbnailService::decode(const Request &request)
{
    Result result;
    if (request.cancel->load()) return result;
    // Never follow the final component, open a FIFO/device, or use a
    // decoder on an unbounded stream.
    const QByteArray path = QFile::encodeName(request.path);
    struct stat before{};
    if (::lstat(path.constData(), &before) || !S_ISREG(before.st_mode)) return result;
    const int pinned = ::open(path.constData(), O_PATH | O_CLOEXEC | O_NOFOLLOW);
    if (pinned < 0) return result;
    struct stat identity{};
    if (::fstat(pinned, &identity) || !sameFile(before, identity)) { ::close(pinned); return result; }
    // Open the exact regular inode, not its potentially replaced pathname.
    const QByteArray handle = QByteArray("/proc/self/fd/") + QByteArray::number(pinned);
    const int fd = ::open(handle.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    ::close(pinned);
    if (fd < 0) return result;
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) { ::close(fd); return result; }
    if (::fstat(fd, &result.identity) || !sameFile(identity, result.identity)) return result;
    result.regular = true;
    const QString key = fileKey(request.path, result.identity);
    bool hit = false;
    {
        QMutexLocker lock(&m_lock);
        if (auto *cached = m_cache.object(key); cached &&
            (cached->side >= request.side || cached->image.isNull())) {
            result.image = cached->image;
            hit = true;
        }
    }
    if (hit) {
        // Reuse a larger cached preview when zooming down, but don't create
        // a larger-than-needed scene graph texture or a duplicate cache entry.
        if (result.image.width() > request.side || result.image.height() > request.side)
            result.image = result.image.scaled(request.side, request.side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        return result;
    }

    // Explicit budgets for untrusted image files: 64 MiB input, 16 MP
    // decoded dimensions and at most 256 px output. Vector and document
    // formats deliberately remain ordinary icons.
    constexpr qint64 inputLimit = 64LL * 1024 * 1024;
    constexpr qint64 pixelLimit = 16LL * 1024 * 1024;
    if (!request.cancel->load() && result.identity.st_size > 0 && result.identity.st_size <= inputLimit) {
        QByteArray format;
        QSize original;
        bool nativeScale = false, transformed = false;
        {
            QImageReader reader(&file);
            reader.setDecideFormatFromContent(true);
            format = reader.format().toLower();
            static const QSet<QByteArray> allowed{"png","jpg","jpeg","webp","gif","bmp","tiff","tif","ico","avif","heif","heic"};
            if (allowed.contains(format)) {
                original = reader.size();
                nativeScale = reader.supportsOption(QImageIOHandler::ScaledSize);
                transformed = reader.transformation() != QImageIOHandler::TransformationNone;
            }
        }
        if (original.isValid()) {
            if (qint64(original.width()) * original.height() <= pixelLimit
                && !request.cancel->load()) {
                QSize scaled = original;
                if (scaled.width() > request.side || scaled.height() > request.side)
                    scaled.scale(request.side, request.side, Qt::KeepAspectRatio);
                ++m_decodes;
                ThumbnailDecode::PngResult streamed;
                if (format=="png" && !transformed && qint64(original.width())*original.height() >= 1024*1024)
                    streamed=ThumbnailDecode::pngThumbnail(file,original,scaled,*request.cancel);
                QImage image=std::move(streamed.image);
                if (!streamed.handled && !request.cancel->load() && file.seek(0)) {
                    // Other formats and complex PNGs retain the existing Qt
                    // decoder. Avoid claiming all codecs can downscale natively.
                    const auto readQt = [scaled](QIODevice *device) {
                        QImageReader reader(device);
                        reader.setDecideFormatFromContent(true);
                        reader.setAutoTransform(true);
                        reader.setScaledSize(scaled);
                        return reader.read();
                    };
                    if (!nativeScale && qint64(original.width())*original.height() > 1024*1024) {
                        // Only the decoder's worker waits, never QML. Duplicate
                        // the pinned descriptor instead of reopening the path.
                        const int duplicate=::fcntl(file.handle(),F_DUPFD_CLOEXEC,0);
                        if (duplicate>=0) {
                            m_reclaimNeeded.store(true);
                            auto promise=std::make_shared<std::promise<QImage>>();
                            auto future=promise->get_future();
                            m_fullDecodePool.start([duplicate,promise,readQt,cancel=request.cancel] {
                                QFile input;
                                QImage result;
                                if (input.open(duplicate,QIODevice::ReadOnly,QFileDevice::AutoCloseHandle)) {
                                    if (!cancel->load() && input.seek(0)) result=readQt(&input);
                                } else ::close(duplicate);
                                promise->set_value(std::move(result));
                            });
                            image=future.get();
                        }
                    } else image=readQt(&file);
                }
                if (!image.isNull() && !request.cancel->load()) {
                    if (image.width() > request.side || image.height() > request.side)
                        image = image.scaled(request.side, request.side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    result.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                }
            }
        }
    }
    struct stat after{};
    if (request.cancel->load() || ::fstat(fd, &after) || !sameFile(result.identity, after)
        || !currentFile(request.path, result.identity)) {
        result.image = {};
        return result;
    }

    // Cache failed decodes as well; key includes nanosecond mtime/ctime,
    // inode and size so even replacing a file with the same name is safe.
    // Account for pixels, key and bookkeeping. A minimum charge also
    // bounds the number of tiny/failed previews (no unbounded negative cache).
    const auto cost = qMax<qsizetype>(4096, result.image.sizeInBytes() + key.size()*2 + 256);
    QMutexLocker lock(&m_lock);
    if (!request.cancel->load())
        m_cache.insert(key, new Cached{result.image, request.side}, cost);
    return result;
}

void ThumbnailService::complete(ThumbnailItem *item, const Request &request, Result result)
{
    --m_running;
    auto it = m_requests.constFind(item);
    if (it != m_requests.cend() && it->serial == request.serial && !request.cancel->load()) {
        // Watch only visible images, then verify identity once more so an
        // atomic replacement between decode and watch cannot display stale pixels.
        if (result.regular && !m_watch.files().contains(request.path))
            m_watch.addPath(request.path);
        if (result.regular && !currentFile(request.path, result.identity)) {
            evictPath(request.path);
            if (request.retry < 1) this->request(item, request.path, request.side, request.retry + 1);
            else item->assign({});
        } else {
            item->assign(std::move(result.image));
        }
    }
    dispatch();
    scheduleReclaim();
}

void ThumbnailService::evictPath(const QString &path)
{
    QMutexLocker lock(&m_lock);
    const QString prefix = path + QChar(0);
    for (const QString &key : m_cache.keys())
        if (key.startsWith(prefix)) m_cache.remove(key);
}

void ThumbnailService::invalidate(const QString &path)
{
    evictPath(path);
    QList<ThumbnailItem *> affected;
    for (auto it = m_requests.cbegin(); it != m_requests.cend(); ++it)
        if (it->path == path) affected << it.key();
    for (auto *item : affected) {
        const auto r = m_requests.value(item);
        request(item, r.path, r.side);
    }
}

void ThumbnailService::setEnabled(bool value)
{
    if (m_enabled == value) return;
    m_enabled = value;
    if (!m_enabled) {
        // The delegates may be destroyed later by QML. Cancel immediately,
        // discard their images and remove watches even before that happens.
        const auto items = m_requests.keys();
        bool hadResources = !items.isEmpty() || m_running > 0;
        for (auto *item : items) { release(item); item->assign({}); }
        {
            QMutexLocker lock(&m_lock);
            hadResources = hadResources || m_cache.totalCost() > 0;
            m_cache.clear();
        }
        if (hadResources) m_reclaimNeeded.store(true);
        scheduleReclaim();
    }
    emit enabledChanged();
}
void ThumbnailService::scheduleReclaim()
{
    if (!m_stopping && m_running == 0 && m_queue.isEmpty() && m_reclaimNeeded.load())
        m_idleReclaim.start();
}
void ThumbnailService::reclaimWhenIdle()
{
    if (m_stopping || m_running || !m_queue.isEmpty() || !m_reclaimNeeded.exchange(false)) return;
#ifdef __GLIBC__
    // Qt's image decoders may free a large buffer without libc returning
    // its pages to the OS. Trim once per settled batch, on the worker,
    // rather than on the GUI thread or after every image. No global
    // allocator configuration; on non-glibc platforms this is a no-op.
    m_pool.start([] { ::malloc_trim(0); });
#endif
}
ThumbnailItem::ThumbnailItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::NoButton);
}
ThumbnailItem::~ThumbnailItem() { if (m_service) m_service->release(this); }
void ThumbnailItem::assign(QImage image)
{
    const bool previous = ready();
    m_image = std::move(image);
    ++m_revision;
    update();
    if (previous != ready()) emit readyChanged();
}
void ThumbnailItem::reschedule()
{
    if (m_service) m_service->release(this);
    assign({});
    if (m_scheduled) return;
    m_scheduled = true;
    QTimer::singleShot(0, this, [this] {
        m_scheduled = false;
        if (m_active && m_service && m_service->enabled()) m_service->request(this, m_path, m_side);
    });
}
void ThumbnailItem::setService(ThumbnailService *service)
{
    if (m_service == service) return;
    if (m_service) {
        disconnect(m_service, &ThumbnailService::enabledChanged, this, &ThumbnailItem::reschedule);
        m_service->release(this);
    }
    m_service = service;
    if (m_service)
        connect(m_service, &ThumbnailService::enabledChanged, this, &ThumbnailItem::reschedule);
    emit serviceChanged();
    reschedule();
}
void ThumbnailItem::setPath(const QString &path)
{
    if (m_path == path) return;
    m_path = path; emit pathChanged(); reschedule();
}
void ThumbnailItem::setStamp(const QString &stamp)
{
    if (m_stamp == stamp) return;
    m_stamp = stamp; emit stampChanged(); reschedule();
}
void ThumbnailItem::setSide(int side)
{
    if (m_side == side) return;
    m_side = side; emit sideChanged(); reschedule();
}
void ThumbnailItem::setActive(bool value)
{
    if (m_active == value) return;
    m_active = value; emit activeChanged(); reschedule();
}
namespace {
class ThumbnailNode : public QSGSimpleTextureNode
{
public:
    quint64 revision = 0;
};
}
QSGNode *ThumbnailItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<ThumbnailNode *>(oldNode);
    if (m_image.isNull() || width() <= 0 || height() <= 0 || !window()) {
        delete node;
        return nullptr;
    }
    if (!node || node->revision != m_revision) {
        delete node;
        // The scene graph owns the texture, and destroys it on the render
        // thread when the delegate leaves the visible area. Unlike a painted
        // item, no additional full-size painting surface is allocated.
        auto *texture = window()->createTextureFromImage(m_image);
        if (!texture) return nullptr;
        node = new ThumbnailNode;
        node->setOwnsTexture(true);
        node->setTexture(texture);
        node->setFiltering(QSGTexture::Linear);
        node->revision = m_revision;
    }
    QSizeF target = m_image.size();
    target.scale(QSizeF(width(), height()), Qt::KeepAspectRatio);
    node->setRect(QRectF((width()-target.width())/2, (height()-target.height())/2,
                         target.width(), target.height()));
    return node;
}
void ThumbnailItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) update();
}

#include "arrangement.h"

#include "errors.h"

#include <QSettings>

#include <utility>

using kladde::ApiReply;
using kladde::HomeLayout;
using kladde::Session;

namespace {

const auto Path = QStringLiteral("/api/dashboard/widgets");
const auto SnapshotPath = QStringLiteral("/api/dashboard/snapshot");
const auto SizesKey = QStringLiteral("home/sizes");
constexpr int Conflict = 409;

} // namespace

Arrangement::Arrangement(Session *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_sizes(QSettings().value(SizesKey).toMap())
{
    // Another user: the last one's goes, and so does an answer under way.
    connect(session, &Session::generationChanged, this, [this] {
        ++m_request;
        m_layout = {};
        m_order.clear();
        m_tiles.clear();
        m_settled = false;
        m_busy = false;
        m_again = false;
        m_error.clear();
        Q_EMIT changed();
    });
    connect(session, &Session::stateChanged, this, [this] {
        if (m_session->state() == Session::State::SignedIn) {
            reload();
        }
    });
}

HomeLayout Arrangement::wanted() const
{
    HomeLayout out = m_layout;
    if (!m_order.isEmpty()) {
        out.setOrder(m_order);
    }
    for (auto it = m_tiles.cbegin(); it != m_tiles.cend(); ++it) {
        out.setTile(it.key(), it.value());
    }
    return out;
}

void Arrangement::read(Read done)
{
    m_session->get(Path, [this, done, request = ++m_request](const ApiReply &r) {
        if (request != m_request) {
            return;
        }
        HomeLayout layout = r.ok() ? HomeLayout::parse(r.data().toObject()) : HomeLayout();
        if (!layout.mayBeDefault()) {
            done(layout, r);
            return;
        }
        m_session->get(SnapshotPath, [this, done, layout, request](const ApiReply &r) mutable {
            if (request != m_request) {
                return;
            }
            if (!r.ok()) {
                done({}, r);
                return;
            }
            layout.setDefault(r.data().toObject().value(QLatin1String("tiles")).toObject().value(QLatin1String("defaultTiles")));
            done(layout, r);
        });
    });
}

// Without an answer the tiles stand as they did; nothing to tell the user about.
void Arrangement::reload()
{
    if (m_busy || m_session->state() != Session::State::SignedIn) {
        return;
    }
    read([this](const HomeLayout &layout, const ApiReply &) {
        if (layout.isRead()) {
            m_layout = layout;
        }
        m_settled = true;
        Q_EMIT changed();
    });
}

void Arrangement::setOrder(const QStringList &kinds)
{
    m_order = kinds;
    Q_EMIT changed();
}

void Arrangement::hide(const QString &kind)
{
    setTile(kind, HomeLayout::Tile::Hidden);
}

void Arrangement::show(const QString &kind)
{
    setTile(kind, HomeLayout::Tile::Shown);
}

void Arrangement::setTile(const QString &kind, HomeLayout::Tile tile)
{
    m_tiles.insert(kind, tile);
    Q_EMIT changed();
}

void Arrangement::setSize(const QString &kind, int size)
{
    m_sizes.insert(kind, size);
    QSettings().setValue(SizesKey, m_sizes);
    Q_EMIT sizesChanged();
}

void Arrangement::save()
{
    if (m_order.isEmpty() && m_tiles.isEmpty()) {
        return;
    }
    if (m_busy) {
        m_again = true;
        return;
    }
    m_busy = true;
    m_error.clear();
    Q_EMIT changed();
    if (m_layout.isRead()) {
        put(Retry::Yes);
        return;
    }
    readThenPut();
}

void Arrangement::readThenPut()
{
    read([this](const HomeLayout &layout, const ApiReply &r) {
        if (!layout.isRead()) {
            fail(r);
            return;
        }
        m_layout = layout;
        put(Retry::No);
    });
}

void Arrangement::put(Retry onConflict)
{
    m_session->put(Path, wanted().body(), [=, this, order = m_order, tiles = m_tiles, request = ++m_request](const ApiReply &r) {
        if (request != m_request) {
            return;
        }
        // Changed on the web meanwhile: the same changes once more, on what stands there now.
        if (r.status == Conflict && onConflict == Retry::Yes) {
            readThenPut();
            return;
        }
        if (!r.ok()) {
            fail(r);
            return;
        }
        m_layout = HomeLayout::parse(r.data().toObject());
        forget(order, tiles);
        m_busy = false;
        Q_EMIT changed();
        if (std::exchange(m_again, false)) {
            save();
        }
    });
}

// HealthLog has these; what was changed since they were sent stays.
void Arrangement::forget(const QStringList &order, const Tiles &tiles)
{
    if (m_order == order) {
        m_order.clear();
    }
    m_tiles.removeIf([&tiles](const auto &change) {
        const auto sent = tiles.constFind(change.key());
        return sent != tiles.cend() && *sent == change.value();
    });
}

void Arrangement::fail(const ApiReply &reply)
{
    m_busy = false;
    m_again = false;
    m_error = tr("The arrangement is not saved: %1").arg(Errors::describe(reply));
    Q_EMIT changed();
}

#include "arrangement.h"

#include "errors.h"

#include <QSettings>

using kladde::ApiReply;
using kladde::HomeLayout;
using kladde::Session;

namespace {

const auto Path = QStringLiteral("/api/dashboard/widgets");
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
        m_busy = false;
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

// Without an answer the tiles stand as the values came; nothing to tell the user about.
void Arrangement::reload()
{
    if (m_busy || m_session->state() != Session::State::SignedIn) {
        return;
    }
    m_session->get(Path, [this, request = ++m_request](const ApiReply &r) {
        if (request != m_request || !r.ok()) {
            return;
        }
        m_layout = HomeLayout::parse(r.data().toObject());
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
    if (m_busy || (m_order.isEmpty() && m_tiles.isEmpty())) {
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
    m_session->get(Path, [this, request = ++m_request](const ApiReply &r) {
        if (request != m_request) {
            return;
        }
        const HomeLayout fresh = HomeLayout::parse(r.data().toObject());
        if (!r.ok() || !fresh.isRead()) {
            fail(r);
            return;
        }
        m_layout = fresh;
        put(Retry::No);
    });
}

void Arrangement::put(Retry onConflict)
{
    m_session->put(Path, wanted().body(), [this, onConflict, request = ++m_request](const ApiReply &r) {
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
        m_order.clear();
        m_tiles.clear();
        m_busy = false;
        Q_EMIT changed();
    });
}

void Arrangement::fail(const ApiReply &reply)
{
    m_busy = false;
    m_error = tr("The arrangement is not saved: %1").arg(Errors::describe(reply));
    Q_EMIT changed();
}

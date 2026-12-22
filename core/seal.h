#pragma once

#include <QByteArray>

#include <optional>

namespace kladde {

// Encryption of what Kladde keeps on disk (Lastenheft NF-02): AES-256-GCM, so a changed
// or cut file is noticed. The key lives in a SecretStore.
constexpr int SealKeyBytes = 32;

QByteArray newSealKey();

// nonce (12 bytes) | ciphertext | tag (16 bytes); a fresh nonce each time. Empty on failure.
QByteArray seal(const QByteArray &key, const QByteArray &plain);

// Nothing when it was not sealed with this key or was changed since.
std::optional<QByteArray> unseal(const QByteArray &key, const QByteArray &sealed);

} // namespace kladde

#include "seal.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <memory>

namespace kladde {

namespace {

constexpr int NonceBytes = 12;
constexpr int TagBytes = 16;

using Context = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

const unsigned char *in(const QByteArray &bytes)
{
    return reinterpret_cast<const unsigned char *>(bytes.constData());
}

unsigned char *out(QByteArray &bytes)
{
    return reinterpret_cast<unsigned char *>(bytes.data());
}

QByteArray randomBytes(int count)
{
    QByteArray bytes(count, Qt::Uninitialized);
    return RAND_bytes(out(bytes), count) == 1 ? bytes : QByteArray();
}

} // namespace

QByteArray newSealKey()
{
    return randomBytes(SealKeyBytes);
}

QByteArray seal(const QByteArray &key, const QByteArray &plain)
{
    const QByteArray nonce = randomBytes(NonceBytes);
    const Context ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    if (key.size() != SealKeyBytes || nonce.isEmpty() || !ctx) {
        return {};
    }

    QByteArray cipher(plain.size(), Qt::Uninitialized);
    QByteArray tag(TagBytes, Qt::Uninitialized);
    int length = 0;
    int rest = 0;
    const bool ok = EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, in(key), in(nonce)) == 1
        && EVP_EncryptUpdate(ctx.get(), out(cipher), &length, in(plain), int(plain.size())) == 1
        && EVP_EncryptFinal_ex(ctx.get(), out(cipher) + length, &rest) == 1
        && EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, TagBytes, tag.data()) == 1;
    return ok ? nonce + cipher + tag : QByteArray();
}

std::optional<QByteArray> unseal(const QByteArray &key, const QByteArray &sealed)
{
    const Context ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    if (key.size() != SealKeyBytes || sealed.size() < NonceBytes + TagBytes || !ctx) {
        return {};
    }

    const QByteArray nonce = sealed.first(NonceBytes);
    const QByteArray cipher = sealed.sliced(NonceBytes, sealed.size() - NonceBytes - TagBytes);
    QByteArray tag = sealed.last(TagBytes);
    QByteArray plain(cipher.size(), Qt::Uninitialized);
    int length = 0;
    int rest = 0;
    const bool ok = EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, in(key), in(nonce)) == 1
        && EVP_DecryptUpdate(ctx.get(), out(plain), &length, in(cipher), int(cipher.size())) == 1
        && EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, TagBytes, tag.data()) == 1
        && EVP_DecryptFinal_ex(ctx.get(), out(plain) + length, &rest) == 1;
    return ok ? std::optional(plain) : std::nullopt;
}

} // namespace kladde

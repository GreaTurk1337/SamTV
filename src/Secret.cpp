#include "Secret.h"
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>

namespace Secret {
static constexpr int KeySize = 32, NonceSize = 12, TagSize = 16;
static QByteArray s_key;

QByteArray protect(const QByteArray &plain)
{
    DATA_BLOB in { DWORD(plain.size()), reinterpret_cast<BYTE *>(const_cast<char *>(plain.data())) }, out {};
    if (!CryptProtectData(&in, L"Profile", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return {};
    const QByteArray result(reinterpret_cast<char *>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return result;
}

QByteArray unprotect(const QByteArray &blob)
{
    DATA_BLOB in { DWORD(blob.size()), reinterpret_cast<BYTE *>(const_cast<char *>(blob.data())) }, out {};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return {};
    const QByteArray result(reinterpret_cast<char *>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return result;
}

static QByteArray randomBytes(int size)
{
    QByteArray bytes(size, 0);
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(bytes.data()), ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        qFatal("No random numbers from Windows");
    return bytes;
}

QByteArray newKey() { return randomBytes(KeySize); }

void setKey(const QByteArray &key) { s_key = key; }

static BCRYPT_ALG_HANDLE algorithm()
{
    static const BCRYPT_ALG_HANDLE handle = [] {
        BCRYPT_ALG_HANDLE h = nullptr;
        if (BCryptOpenAlgorithmProvider(&h, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0
            || BCryptSetProperty(h, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)), sizeof BCRYPT_CHAIN_MODE_GCM, 0) != 0)
            qFatal("AES is not available");
        return h;
    }();
    return handle;
}

// data: nonce + tag + text, changed in place. One key handle per call, because the import and the interface run at the same time.
static bool cipher(QByteArray &data, bool encrypt)
{
    if (s_key.size() != KeySize)
        qFatal("No profile key");
    auto *bytes = reinterpret_cast<PUCHAR>(data.data());
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = bytes;
    info.cbNonce = NonceSize;
    info.pbTag = bytes + NonceSize;
    info.cbTag = TagSize;
    BCRYPT_KEY_HANDLE key = nullptr;
    if (BCryptGenerateSymmetricKey(algorithm(), &key, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char *>(s_key.constData())), KeySize, 0) != 0)
        return false;
    PUCHAR text = bytes + NonceSize + TagSize;
    const ULONG size = ULONG(data.size()) - NonceSize - TagSize;
    ULONG written = 0;
    const NTSTATUS status = encrypt ? BCryptEncrypt(key, text, size, &info, nullptr, 0, text, size, &written, 0)
                                    : BCryptDecrypt(key, text, size, &info, nullptr, 0, text, size, &written, 0);
    BCryptDestroyKey(key);
    return status == 0;
}

QString seal(const QString &text)
{
    if (text.isEmpty())
        return {};
    QByteArray data = randomBytes(NonceSize) + QByteArray(TagSize, 0) + text.toUtf8();
    if (!cipher(data, true))
        qFatal("Could not encrypt an address");
    return QString::fromLatin1(data.toBase64());
}

QString open(const QString &sealed)
{
    QByteArray data = QByteArray::fromBase64(sealed.toLatin1());
    if (data.size() <= NonceSize + TagSize || !cipher(data, false))
        return {};
    return QString::fromUtf8(data.mid(NonceSize + TagSize));
}

QString digest(const QString &text)
{
    return QString::fromLatin1(QMessageAuthenticationCode::hash(text.toUtf8(), s_key, QCryptographicHash::Sha256).toHex().left(32));
}
}

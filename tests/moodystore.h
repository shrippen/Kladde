#pragma once

#include "secretstore.h"

#include <functional>

// A keychain that can be told not to answer.
class MoodySecretStore : public kladde::MemorySecretStore
{
public:
    void read(const QString &key, ReadDone done) override
    {
        ++asked;
        if (holds)
            held = [this, key, done] { MemorySecretStore::read(key, done); };
        else if (cancelled)
            done(kladde::SecretRead::Missing, {});
        else if (silent)
            done(kladde::SecretRead::NoAnswer, {});
        else
            MemorySecretStore::read(key, std::move(done));
    }
    void write(const QString &key, const QString &value, Done done) override
    {
        ++asked;
        if (silent)
            done(false);
        else
            MemorySecretStore::write(key, value, std::move(done));
    }
    bool silent = false;
    // libsecret says "no such entry" when the user cancels the prompt that unlocks it.
    bool cancelled = false;
    // The answer is still to come (`held`).
    bool holds = false;
    std::function<void()> held;
    int asked = 0;
};

add_library(kladde-core STATIC
    sample.h
    hcjson.h hcjson.cpp
    mapper.h mapper.cpp
    batch.h batch.cpp
    http.h http.cpp
    healthlogclient.h healthlogclient.cpp
    secretstore.h
    session.h session.cpp
    pkce.h pkce.cpp
    api.h api.cpp
    medication.h medication.cpp
    newmedication.h newmedication.cpp
    plan.h plan.cpp
    pack.h pack.cpp
    sideeffect.h sideeffect.cpp
    reminder.h reminder.cpp
    workout.h workout.cpp
    units.h units.cpp
    readings.h readings.cpp
    homelayout.h homelayout.cpp
    seal.h seal.cpp
    outbox.h outbox.cpp
    cache.h cache.cpp
)
target_include_directories(kladde-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kladde-core PUBLIC Qt6::Core Qt6::Network)

# Encryption of what is kept on disk (seal). On Android the library Qt uses for HTTPS, which
# the APK carries anyway (app/CMakeLists.txt).
if(ANDROID)
    set(OPENSSL_INCLUDE_DIR "${KLADDE_ANDROID_DEPS}/openssl/include" CACHE PATH "")
    set(OPENSSL_CRYPTO_LIBRARY "${KLADDE_ANDROID_DEPS}/openssl/libcrypto_3.so" CACHE FILEPATH "")
endif()
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
target_link_libraries(kladde-core PRIVATE OpenSSL::Crypto)

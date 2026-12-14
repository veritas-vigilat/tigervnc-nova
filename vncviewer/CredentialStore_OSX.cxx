/* Copyright 2026 TigerVNC Nova contributors
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <string.h>

#include <stdexcept>
#include <string>
#include <vector>

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#include <core/LogWriter.h>
#include <core/string.h>

#include "CredentialStore.h"

// Generic password items use kSecAttrService = "TigerVNC" and
// kSecAttrAccount = server. Since kSecAttrAccount identifies the
// server, both the user name and the password are stored in
// kSecValueData as UTF-8 bytes encoded as:
//   <user bytes> '\0' <password bytes>
// User names cannot contain NUL bytes, so the first NUL byte
// unambiguously separates user and password (either of which may be
// empty).

static core::LogWriter vlog("Credentials");

namespace {

  template<typename T>
  class CFRef {
  public:
    explicit CFRef(T ref = nullptr) : ptr(ref) {}
    ~CFRef()
    {
      if (ptr != nullptr)
        CFRelease(ptr);
    }

    CFRef(const CFRef&) = delete;
    CFRef& operator=(const CFRef&) = delete;

    T get() const { return ptr; }
    T* out()
    {
      if (ptr != nullptr) {
        CFRelease(ptr);
        ptr = nullptr;
      }
      return &ptr;
    }
    explicit operator bool() const { return ptr != nullptr; }

  private:
    T ptr;
  };

  void wipeBuffer(void* buf, size_t len)
  {
    volatile unsigned char* p = static_cast<volatile unsigned char*>(buf);
    while (len-- > 0)
      *p++ = 0;
  }

  struct WipeGuard {
    void* ptr;
    size_t len;

    WipeGuard(void* p, size_t n) : ptr(p), len(n) {}
    ~WipeGuard()
    {
      if ((ptr != nullptr) && (len > 0))
        wipeBuffer(ptr, len);
    }

    WipeGuard(const WipeGuard&) = delete;
    WipeGuard& operator=(const WipeGuard&) = delete;
  };

  CFStringRef createCFString(const std::string& s)
  {
    return CFStringCreateWithBytes(kCFAllocatorDefault,
                                   reinterpret_cast<const UInt8*>(s.data()),
                                   static_cast<CFIndex>(s.size()),
                                   kCFStringEncodingUTF8,
                                   false);
  }

  std::string formatSecError(OSStatus status)
  {
    CFRef<CFStringRef> msg(SecCopyErrorMessageString(status, nullptr));
    if (msg) {
      CFIndex len = CFStringGetLength(msg.get());
      CFIndex maxSize =
        CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
      if (maxSize > 0) {
        std::vector<char> buf(static_cast<size_t>(maxSize));
        if (CFStringGetCString(msg.get(), buf.data(), maxSize,
                               kCFStringEncodingUTF8)) {
          return core::format("%s (OSStatus %d)",
                              buf.data(), static_cast<int>(status));
        }
      }
    }
    return core::format("OSStatus %d", static_cast<int>(status));
  }

}

namespace credentials {

  bool available()
  {
    return true;
  }

  bool load(const std::string& server,
            std::string* user, std::string* password)
  {
    CFRef<CFStringRef> cfServer(createCFString(server));
    if (!cfServer) {
      vlog.error("Failed to encode server name for keychain lookup");
      return false;
    }

    const void* keys[] = {
      kSecClass,
      kSecAttrService,
      kSecAttrAccount,
      kSecReturnData,
      kSecMatchLimit,
    };
    const void* values[] = {
      kSecClassGenericPassword,
      CFSTR("TigerVNC"),
      cfServer.get(),
      kCFBooleanTrue,
      kSecMatchLimitOne,
    };

    CFRef<CFDictionaryRef> query(CFDictionaryCreate(
      kCFAllocatorDefault, keys, values,
      static_cast<CFIndex>(sizeof(keys) / sizeof(keys[0])),
      &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
    if (!query) {
      vlog.error("Failed to build keychain query for %s", server.c_str());
      return false;
    }

    CFRef<CFTypeRef> result;
    OSStatus status = SecItemCopyMatching(query.get(), result.out());
    if (status == errSecItemNotFound)
      return false;
    if (status != errSecSuccess) {
      vlog.error("Failed to read credentials for %s: %s",
                 server.c_str(), formatSecError(status).c_str());
      return false;
    }

    if (!result || (CFGetTypeID(result.get()) != CFDataGetTypeID())) {
      vlog.error("Unexpected keychain item type for %s", server.c_str());
      return false;
    }

    CFDataRef data = static_cast<CFDataRef>(result.get());
    const UInt8* bytes = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    if ((bytes == nullptr) || (len <= 0)) {
      vlog.error("Stored credential for %s is empty", server.c_str());
      return false;
    }

    const void* sep = memchr(bytes, '\0', static_cast<size_t>(len));
    if (sep == nullptr) {
      vlog.error("Stored credential for %s has invalid format", server.c_str());
      return false;
    }

    size_t userLen =
      static_cast<size_t>(static_cast<const UInt8*>(sep) - bytes);
    size_t passLen = static_cast<size_t>(len) - userLen - 1;

    if (user != nullptr)
      user->assign(reinterpret_cast<const char*>(bytes), userLen);
    if (password != nullptr) {
      password->assign(reinterpret_cast<const char*>(bytes) + userLen + 1,
                       passLen);
    }

    return true;
  }

  void store(const std::string& server,
             const std::string& user, const std::string& password)
  {
    if (user.find('\0') != std::string::npos)
      throw std::runtime_error("User name cannot contain NUL bytes");

    CFRef<CFStringRef> cfServer(createCFString(server));
    if (!cfServer)
      throw std::runtime_error("Failed to encode server name for keychain");

    std::vector<UInt8> secret;
    secret.reserve(user.size() + 1 + password.size());
    const UInt8* userBytes = reinterpret_cast<const UInt8*>(user.data());
    const UInt8* passBytes = reinterpret_cast<const UInt8*>(password.data());
    secret.insert(secret.end(), userBytes, userBytes + user.size());
    secret.push_back(0);
    secret.insert(secret.end(), passBytes, passBytes + password.size());
    WipeGuard wipe(secret.data(), secret.size());

    CFRef<CFDataRef> cfSecret(CFDataCreate(
      kCFAllocatorDefault, secret.data(), static_cast<CFIndex>(secret.size())));
    if (!cfSecret)
      throw std::runtime_error("Failed to allocate keychain secret data");

    const void* addKeys[] = {
      kSecClass,
      kSecAttrService,
      kSecAttrAccount,
      kSecValueData,
    };
    const void* addValues[] = {
      kSecClassGenericPassword,
      CFSTR("TigerVNC"),
      cfServer.get(),
      cfSecret.get(),
    };

    CFRef<CFDictionaryRef> addDict(CFDictionaryCreate(
      kCFAllocatorDefault, addKeys, addValues,
      static_cast<CFIndex>(sizeof(addKeys) / sizeof(addKeys[0])),
      &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
    if (!addDict)
      throw std::runtime_error("Failed to build keychain attributes");

    OSStatus status = SecItemAdd(addDict.get(), nullptr);
    if (status == errSecDuplicateItem) {
      const void* queryKeys[] = {
        kSecClass,
        kSecAttrService,
        kSecAttrAccount,
      };
      const void* queryValues[] = {
        kSecClassGenericPassword,
        CFSTR("TigerVNC"),
        cfServer.get(),
      };
      CFRef<CFDictionaryRef> queryDict(CFDictionaryCreate(
        kCFAllocatorDefault, queryKeys, queryValues,
        static_cast<CFIndex>(sizeof(queryKeys) / sizeof(queryKeys[0])),
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks));
      if (!queryDict)
        throw std::runtime_error("Failed to build keychain update query");

      const void* updateKeys[] = {
        kSecValueData,
      };
      const void* updateValues[] = {
        cfSecret.get(),
      };
      CFRef<CFDictionaryRef> updateDict(CFDictionaryCreate(
        kCFAllocatorDefault, updateKeys, updateValues,
        static_cast<CFIndex>(sizeof(updateKeys) / sizeof(updateKeys[0])),
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks));
      if (!updateDict)
        throw std::runtime_error("Failed to build keychain update attributes");

      status = SecItemUpdate(queryDict.get(), updateDict.get());
    }

    if (status != errSecSuccess) {
      throw std::runtime_error(core::format("Failed to store credentials: %s",
                                            formatSecError(status).c_str()));
    }
  }

  void remove(const std::string& server)
  {
    CFRef<CFStringRef> cfServer(createCFString(server));
    if (!cfServer) {
      vlog.error("Failed to encode server name for keychain removal");
      return;
    }

    const void* keys[] = {
      kSecClass,
      kSecAttrService,
      kSecAttrAccount,
    };
    const void* values[] = {
      kSecClassGenericPassword,
      CFSTR("TigerVNC"),
      cfServer.get(),
    };

    CFRef<CFDictionaryRef> query(CFDictionaryCreate(
      kCFAllocatorDefault, keys, values,
      static_cast<CFIndex>(sizeof(keys) / sizeof(keys[0])),
      &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
    if (!query) {
      vlog.error("Failed to build keychain removal query for %s",
                 server.c_str());
      return;
    }

    OSStatus status = SecItemDelete(query.get());
    if ((status != errSecSuccess) && (status != errSecItemNotFound)) {
      vlog.error("Failed to remove credentials for %s: %s",
                 server.c_str(), formatSecError(status).c_str());
    }
  }

}

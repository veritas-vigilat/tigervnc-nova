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

#include <windows.h>
#include <wincred.h>

#include <string.h>

#include <stdexcept>
#include <string>
#include <vector>

#include <core/Exception.h>
#include <core/LogWriter.h>
#include <core/string.h>

#include "CredentialStore.h"

static core::LogWriter vlog("Credentials");

namespace {

  // CredWriteW documents CRED_MAX_CREDENTIAL_BLOB_SIZE as 5 * 512 bytes.
  const size_t maxCredentialBlobSize = 5 * 512;

  struct CredGuard {
    PCREDENTIALW cred;

    CredGuard() : cred(nullptr) {}
    ~CredGuard()
    {
      if (cred != nullptr) {
        if ((cred->CredentialBlob != nullptr) && (cred->CredentialBlobSize > 0))
          SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
        CredFree(cred);
      }
    }

    CredGuard(const CredGuard&) = delete;
    CredGuard& operator=(const CredGuard&) = delete;
  };

  struct WipeGuard {
    void* ptr;
    size_t len;

    WipeGuard(void* p, size_t n) : ptr(p), len(n) {}
    ~WipeGuard()
    {
      if ((ptr != nullptr) && (len > 0))
        SecureZeroMemory(ptr, len);
    }

    WipeGuard(const WipeGuard&) = delete;
    WipeGuard& operator=(const WipeGuard&) = delete;
  };

  std::vector<wchar_t> utf8ToWide(const std::string& s)
  {
    std::wstring w = core::utf8ToUTF16(s.c_str(), s.size());
    std::vector<wchar_t> out(w.begin(), w.end());
    out.push_back(L'\0');
    return out;
  }

  std::vector<wchar_t> targetName(const std::string& server)
  {
    return utf8ToWide("TigerVNC:" + server);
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
    std::vector<wchar_t> target = targetName(server);
    CredGuard guard;

    if (!CredReadW(target.data(), CRED_TYPE_GENERIC, 0, &guard.cred)) {
      DWORD err = GetLastError();
      if (err == ERROR_NOT_FOUND)
        return false;
      vlog.error("Failed to read credentials for %s: %s",
                 server.c_str(), core::win32_error("CredReadW", err).what());
      return false;
    }

    if (user != nullptr) {
      if (guard.cred->UserName != nullptr)
        *user = core::utf16ToUTF8(guard.cred->UserName);
      else
        user->clear();
    }

    if (password != nullptr) {
      if ((guard.cred->CredentialBlob != nullptr) &&
          (guard.cred->CredentialBlobSize > 0)) {
        password->assign(reinterpret_cast<const char*>(guard.cred->CredentialBlob),
                         guard.cred->CredentialBlobSize);
      } else {
        password->clear();
      }
    }

    return true;
  }

  void store(const std::string& server,
             const std::string& user, const std::string& password)
  {
    if (password.size() > maxCredentialBlobSize)
      throw std::runtime_error("Password is too long to store");

    std::vector<wchar_t> target = targetName(server);
    std::vector<wchar_t> wideUser;
    if (!user.empty())
      wideUser = utf8ToWide(user);

    const BYTE* passBytes = reinterpret_cast<const BYTE*>(password.data());
    std::vector<BYTE> blob(passBytes, passBytes + password.size());
    WipeGuard wipe(blob.empty() ? nullptr : blob.data(), blob.size());

    CREDENTIALW cred;
    memset(&cred, 0, sizeof(cred));
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = target.data();
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = wideUser.empty() ? nullptr : wideUser.data();
    cred.CredentialBlobSize = static_cast<DWORD>(blob.size());
    cred.CredentialBlob = blob.empty() ? nullptr : blob.data();

    if (!CredWriteW(&cred, 0))
      throw core::win32_error("CredWriteW", GetLastError());
  }

  void remove(const std::string& server)
  {
    std::vector<wchar_t> target = targetName(server);

    if (!CredDeleteW(target.data(), CRED_TYPE_GENERIC, 0)) {
      DWORD err = GetLastError();
      if (err != ERROR_NOT_FOUND) {
        vlog.error("Failed to remove credentials for %s: %s",
                   server.c_str(), core::win32_error("CredDeleteW", err).what());
      }
    }
  }

}

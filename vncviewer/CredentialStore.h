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

#ifndef __CREDENTIALSTORE_H__
#define __CREDENTIALSTORE_H__

#include <string>

// Storage of user names and passwords for servers in the credential
// store of the operating system (Credential Manager on Windows,
// Keychain on macOS). Nothing is ever written to our own files, and
// passwords must never be logged.
//
// A server is identified by the string the caller passes, which must
// already be in a canonical form (same string for the same server).

namespace credentials {

  // Whether credentials can be stored on this system at all. When
  // false, load() finds nothing, and store() throws.
  bool available();

  // Fetches the credentials stored for a server. Returns false if
  // there are none, or if they could not be read (which is logged,
  // without the password).
  bool load(const std::string& server,
            std::string* user, std::string* password);

  // Stores, or replaces, the credentials for a server. The user name
  // may be empty. Throws std::exception on failure.
  void store(const std::string& server,
             const std::string& user, const std::string& password);

  // Removes the credentials for a server. Not an error if there are
  // none. Failures are logged, not thrown.
  void remove(const std::string& server);

}

#endif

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

#include <stdexcept>

#include <core/LogWriter.h>

#include "CredentialStore.h"

static core::LogWriter vlog("Credentials");

namespace credentials {

  bool available()
  {
    return false;
  }

  bool load(const std::string& /*server*/,
            std::string* /*user*/, std::string* /*password*/)
  {
    return false;
  }

  void store(const std::string& /*server*/,
             const std::string& /*user*/, const std::string& /*password*/)
  {
    throw std::runtime_error("Credential storage is not available on this platform");
  }

  void remove(const std::string& /*server*/)
  {
  }

}

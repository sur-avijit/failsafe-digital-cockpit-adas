/*
 * Copyright 2026 Avijit Sur
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0.
 * You may not use this file except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 */

#include "adas_server.hpp"

namespace adas {

/* 
* Minimal JSON reader for the flat ADAS server configuration file.
* Values may be JSON strings or numbers. Nested objects/arrays are intentionally
* not supported!
*/
bool parseFlatJsonObject(const std::string& input,
                         std::map<std::string, std::string>& values,
                         std::string& error) {
  size_t pos = 0;
  auto skipWs = [&]() {
    while (pos < input.size() &&
           std::isspace(static_cast<unsigned char>(input[pos]))) ++pos;
  };
  auto parseString = [&](std::string& out) -> bool {
  
    if (pos >= input.size() || input[pos] != '"') { return false; }
    ++pos;
    out.clear();
    while (pos < input.size()) {
      const char ch = input[pos++];
      if (ch == '"') return true;
      if (ch == '\\') {
        if (pos >= input.size()) return false;
        const char escaped = input[pos++];
        switch (escaped) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          default: return false;
        }
      } 
      else {
        if (static_cast<unsigned char>(ch) < 0x20) return false;
        out.push_back(ch);
      }
    }
    return false;
  };

  skipWs();
  if (pos >= input.size() || input[pos++] != '{') {
    error = "configuration root must be a JSON object";
    return false;
  }
  skipWs();
  if (pos < input.size() && input[pos] == '}') {
    ++pos;
    skipWs();
    if (pos != input.size()) {
      error = "unexpected data after JSON object";
      return false;
    }
    return true;
  }

  while (pos < input.size()) {
    skipWs();
    std::string key;
    if (!parseString(key)) {
      error = "expected a quoted JSON property name";
      return false;
    }
    skipWs();
    if (pos >= input.size() || input[pos++] != ':') {
      error = "expected ':' after property name";
      return false;
    }
    skipWs();

    std::string value;
    if (pos < input.size() && input[pos] == '"') {
      if (!parseString(value)) {
        error = "invalid JSON string value for '" + key + "'";
        return false;
      }
    } 
    else {
      const size_t start = pos;
      while (pos < input.size() && input[pos] != ',' && input[pos] != '}' &&
             !std::isspace(static_cast<unsigned char>(input[pos]))) ++pos;
      if (start == pos) {
        error = "missing value for '" + key + "'";
        return false;
      }
      value = input.substr(start, pos - start);
      if (value == "null" || value == "true" || value == "false" ||
          value.find_first_of("[]{}") != std::string::npos) {
        error = "property '" + key + "' must be a string or number";
        return false;
      }
    }

    if (!values.emplace(key, value).second) {
      error = "duplicate property '" + key + "'";
      return false;
    }
    skipWs();
    if (pos >= input.size()) break;
    if (input[pos] == '}') {
      ++pos;
      skipWs();
      if (pos != input.size()) {
        error = "unexpected data after JSON object";
        return false;
      }
      return true;
    }
    if (input[pos++] != ',') {
      error = "expected ',' or '}' after property value";
      return false;
    }
  }
  error = "unterminated JSON object";
  
  return false;
}


bool parseConfigInteger(const std::map<std::string, 
                        std::string>& values,
                        const char* key, 
                        long minValue, 
                        long maxValue,
                        long& output, 
                        std::string& error, 
                        int base = 10) {
                        
  const auto it = values.find(key);
  if (it == values.end()) return true;
  errno = 0;
  char* end = nullptr;
  const long parsed = std::strtol(it->second.c_str(), &end, base);
  if (errno != 0 || end == it->second.c_str() || *end != '\0' ||
      parsed < minValue || parsed > maxValue) {
    error = std::string("invalid value for '") + key + "': " + it->second;
    return false;
  }
  output = parsed;
  return true;
}


bool loadAdasServerConfig(const char* path, 
                          int&  telemetryPort,
                          char* supervisorHost, 
                          size_t supervisorHostSize,
                          int& supervisorPort, 
                          char* supervisorToken,
                          size_t supervisorTokenSize,
                          std::string& supervisorTransport,
                          std::string& sharedMemoryName,
                          uintptr_t& sharedMemoryFactoryPaddr,
                          int& sharedMemoryInterrupt) {
                          
  std::ifstream file(path);
  if (!file) {
    std::cerr << "[CONFIG] Cannot open configuration file: " << path
              << std::endl;
    return false;
  }
  std::ostringstream buffer;
  buffer << file.rdbuf();
  if (!file.good() && !file.eof()) {
    std::cerr << "[CONFIG] Error reading configuration file: " << path
              << std::endl;
    return false;
  }

  std::map<std::string, std::string> values;
  std::string error;
  if (!parseFlatJsonObject(buffer.str(), values, error)) {
    std::cerr << "[CONFIG] " << error << std::endl;
    return false;
  }
  const auto fail = [&error]() {
    std::cerr << "[CONFIG] " << error << std::endl;
    return false;
  };

  long number = telemetryPort;
  if (!parseConfigInteger(values, "telemetry_port", 1, 65535,
                          number, error)) return fail();
  telemetryPort = static_cast<int>(number);

  number = supervisorPort;
  if (!parseConfigInteger(values, "supervisor_port", 1, 65535,
                          number, error)) return fail();
  supervisorPort = static_cast<int>(number);

  number = sharedMemoryInterrupt;
  if (!parseConfigInteger(values, "shared_memory_interrupt", 0, 255,
                          number, error)) return fail();
  sharedMemoryInterrupt = static_cast<int>(number);

  const auto addressIt = values.find("shared_memory_factory_paddr");
  if (addressIt != values.end()) {
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed =
        std::strtoull(addressIt->second.c_str(), &end, 0);
    if (errno != 0 || end == addressIt->second.c_str() || *end != '\0' ||
        parsed == 0 ||
        parsed > static_cast<unsigned long long>(UINTPTR_MAX)) {
      error = "invalid value for 'shared_memory_factory_paddr': " +
              addressIt->second;
      return fail();
    }
    sharedMemoryFactoryPaddr = static_cast<uintptr_t>(parsed);
  }

  const auto copyString = [&](const char* key, char* destination,
                              size_t capacity, size_t minLength,
                              const char* description) -> bool {
    const auto it = values.find(key);
    if (it == values.end()) return true;
    if (it->second.size() < minLength || it->second.size() >= capacity) {
      error = std::string("invalid length for '") + key + "' (" +
              description + ")";
      return false;
    }
    std::memcpy(destination, it->second.c_str(), it->second.size() + 1);
    return true;
  };

  if (!copyString("supervisor_host", supervisorHost, supervisorHostSize,
                  1, "must fit in destination buffer") ||
      !copyString("supervisor_token", supervisorToken, supervisorTokenSize,
                  16, "must contain 16-127 characters")) return fail();

  const auto transportIt = values.find("supervisor_transport");
  if (transportIt != values.end()) supervisorTransport = transportIt->second;
  const auto shmNameIt = values.find("shared_memory_name");
  if (shmNameIt != values.end()) sharedMemoryName = shmNameIt->second;

  if (supervisorTransport != "tcp" &&
      supervisorTransport != "shared_memory") {
    error = "supervisor_transport must be 'tcp' or 'shared_memory'";
    return fail();
  }
  if (sharedMemoryName.empty() ||
      sharedMemoryName.size() >= GUEST_SHM_MAX_NAME) {
    error = "shared_memory_name must contain 1-31 characters";
    return fail();
  }

  in_addr address{};
  if (inet_pton(AF_INET, supervisorHost, &address) != 1) {
    error = std::string("supervisor_host is not a valid IPv4 address: ") +
            supervisorHost;
    return fail();
  }
  return true;
}

void printUsage(const char* program) {

  std::cout << "Usage: " << program << " --config <path>\\n"
            << "       " << program << " --help\\n"
            << "The JSON config supports: telemetry_port, supervisor_host, "
               "supervisor_port, supervisor_token, supervisor_transport, "
               "shared_memory_name, shared_memory_factory_paddr, "
               "shared_memory_interrupt.\\n";
}


} // namespace adas

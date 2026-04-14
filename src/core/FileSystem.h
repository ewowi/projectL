#pragma once
#include <string>

// FileSystem.h — platform-agnostic file read/write helpers.
// On Arduino (ESP32): wraps LittleFS. Caller must call LittleFS.begin() first.
// On PC / Raspberry Pi: wraps std::fstream. Relative paths resolve from CWD.

#ifdef ARDUINO
  #include <LittleFS.h>

  // LittleFS requires all paths to begin with '/'.
  // Callers may omit it (e.g. "state/sine1.json"); this helper adds it if needed.
  inline std::string fsPath(const char* path) {
      return (path[0] == '/') ? path : (std::string("/") + path);
  }

  inline std::string readFile(const char* path) {
      std::string p = fsPath(path);
      if (!LittleFS.exists(p.c_str())) return {};
      File f = LittleFS.open(p.c_str(), "r");
      if (!f) return {};
      std::string s;
      s.reserve(f.size());
      while (f.available())
          s += static_cast<char>(f.read());
      f.close();
      return s;
  }

  inline bool writeFile(const char* path, const std::string& content) {
      std::string p = fsPath(path);
      File f = LittleFS.open(p.c_str(), "w");
      if (!f) return false;
      f.print(content.c_str());
      f.close();
      return true;
  }

  // Creates a directory (and any missing parents) if it does not exist.
  // LittleFS on ESP32 supports directories via mkdir; parent dirs must exist.
  inline void makeDirectory(const char* path) {
      std::string p = fsPath(path);
      if (!LittleFS.exists(p.c_str()))
          LittleFS.mkdir(p.c_str());
  }

#else
  #include <fstream>
  #include <sstream>
  #include <filesystem>

  inline std::string readFile(const char* path) {
      std::ifstream f(path);
      if (!f) return {};
      std::ostringstream ss;
      ss << f.rdbuf();
      return ss.str();
  }

  inline bool writeFile(const char* path, const std::string& content) {
      std::ofstream f(path);
      if (!f) return false;
      f << content;
      return static_cast<bool>(f);
  }

  // Creates a directory (and any missing parents) if it does not exist.
  inline void makeDirectory(const char* path) {
      std::filesystem::create_directories(path);
  }

#endif

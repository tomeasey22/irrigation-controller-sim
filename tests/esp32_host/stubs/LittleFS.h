#pragma once
#include <stddef.h>
#include <stdint.h>
#include <map>
#include <string>
#include <vector>

class File {
  public:
    File() : data_(nullptr) {}
    File(std::vector<uint8_t>* d, bool w) : data_(d), canWrite_(w) {}
    explicit operator bool() const { return data_ != nullptr; }
    size_t size() const { return data_ ? data_->size() : 0; }
    size_t read(uint8_t* buf, size_t n);
    size_t write(const uint8_t* buf, size_t n);
    bool seek(uint32_t p) { if (!data_ || p > data_->size()) return false; pos_ = p; return true; }
    void close() { data_ = nullptr; }
  private:
    std::vector<uint8_t>* data_;
    bool canWrite_ = false;
    size_t pos_ = 0;
};

class LittleFSFS {
  public:
    bool begin(bool) { return mounted; }
    File open(const char* path, const char* mode);
    std::map<std::string, std::vector<uint8_t>> files;
    bool mounted = true;
};
extern LittleFSFS LittleFS;

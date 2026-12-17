// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "camera_types.hpp"
#include <vector>
#include <sys/stat.h>
namespace nbt { namespace cameras {
bool parseCamera(const char* line, Camera& camera);
class Database {
    time_t modified_;
    off_t size_;
    int error_;
    ino_t inode_;
    char date_[40];
    std::vector<Camera> records_;
    bool failure(const char* path, int code);
public:
    Database() : modified_(0), size_(-1), error_(0), inode_(0) {date_[0]=0;}
    const char* date() const { return date_; }
    int error() const {return error_;}
    bool reload(const char* path,bool strict=false);
    const std::vector<Camera>& records() const { return records_; }
};
} }

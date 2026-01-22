// index_disk.hpp
#pragma once
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>
#include <stdexcept>
#include "block.hpp"

struct IndexHdr {
    uint32_t magic;     // 'IBTX' = 0x49525458
    uint32_t version;   // 1
    uint32_t root_pid;  // page id of current root
    uint32_t page_count;// number of node pages written (pids 1..page_count)
    // followed by:
    // - type_dir[page_count] (uint8_t each): 0=internal, 1=leaf
    // - nkeys[page_count]    (uint32_t each)
};

class IndexDisk {
    std::fstream f_;
    std::string  path_;
public:
    explicit IndexDisk(const std::string& p): path_(p){
        f_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
        if (!f_.is_open()){
            f_.clear();
            f_.open(path_, std::ios::out | std::ios::binary);
            f_.close();
            f_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
        }
        if (!f_.is_open()) throw std::runtime_error("open index file failed: " + path_);
    }

    void write_page(uint32_t pid, const std::vector<uint8_t>& page){
        if (page.size() != BLOCK_SIZE_BYTES) throw std::runtime_error("bad page size");
        f_.seekp((std::streamoff)pid * BLOCK_SIZE_BYTES, std::ios::beg);
        if(!f_.good()) throw std::runtime_error("seekp failed");
        f_.write(reinterpret_cast<const char*>(page.data()), page.size());
        if(!f_.good()) throw std::runtime_error("write failed");
        f_.flush();
    }

    void read_page(uint32_t pid, std::vector<uint8_t>& page){
        page.resize(BLOCK_SIZE_BYTES);
        f_.seekg((std::streamoff)pid * BLOCK_SIZE_BYTES, std::ios::beg);
        if(!f_.good()) throw std::runtime_error("seekg failed");
        f_.read(reinterpret_cast<char*>(page.data()), page.size());
        if(!f_.good()) throw std::runtime_error("read failed");
    }
};
#pragma once
#include "block.hpp"
#include <fstream>
#include <string>

class DBDisk {
    std::fstream file;
    std::string  path;
public:
    explicit DBDisk(const std::string& disk_path);

    void write_block(uint32_t block_id, const Block& b);
    void read_block(uint32_t block_id, Block& b);

    uint32_t total_blocks();
};

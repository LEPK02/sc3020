#include "db_disk.hpp"
#include <stdexcept>

DBDisk::DBDisk(const std::string& disk_path) : path(disk_path) {
    file.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file.is_open()) {
        file.clear();
        file.open(path, std::ios::out | std::ios::binary);
        file.close();
        file.open(path, std::ios::in | std::ios::out | std::ios::binary);
    }
    if (!file.is_open()) throw std::runtime_error("Failed to open simulated disk file: " + path);
}

void DBDisk::write_block(uint32_t block_id, const Block& b) {
    file.seekp((std::streamoff)block_id * BLOCK_SIZE_BYTES, std::ios::beg);
    if (!file.good()) throw std::runtime_error("seekp failed");
    file.write(reinterpret_cast<const char*>(b.hdr.data()), BLOCK_HEADER_BYTES);
    file.write(reinterpret_cast<const char*>(b.payload.data()), b.payload.size());
    if (!file.good()) throw std::runtime_error("write failed");
    file.flush();
}

void DBDisk::read_block(uint32_t block_id, Block& b) {
    file.seekg((std::streamoff)block_id * BLOCK_SIZE_BYTES, std::ios::beg);
    if (!file.good()) throw std::runtime_error("seekg failed");
    file.read(reinterpret_cast<char*>(b.hdr.data()), BLOCK_HEADER_BYTES);
    file.read(reinterpret_cast<char*>(b.payload.data()), b.payload.size());
    if (!file.good()) throw std::runtime_error("read failed");
}

uint32_t DBDisk::total_blocks() {
    file.seekg(0, std::ios::end);           // move to end of file
    std::streamoff size = file.tellg();    // get file size in bytes
    if (size < 0) throw std::runtime_error("Failed to get file size");
    return static_cast<uint32_t>(size / BLOCK_SIZE_BYTES);
}

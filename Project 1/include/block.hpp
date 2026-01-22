#pragma once
#include <array>
#include <cstdint>
#include <vector>

static constexpr uint32_t BLOCK_SIZE_BYTES   = 1024 * 2;
static constexpr uint32_t BLOCK_HEADER_INTS  = 10;
static constexpr uint32_t BLOCK_HEADER_BYTES = BLOCK_HEADER_INTS * 4;

//------------------------- Block Layout
// Block header (10×4B = 40B, stored as int32_t fields):
// [0] magic : 0x44415441 ("DATA") for data blocks, 0x48454144 ("HEAD") for file header
// [1] version: 1
// [2] block id: 0 based index on disk
// [3] block_type : 0=header, 1=data
// [4] rec_count : no. of valid records in this block (data blocks only)
// [5] next_block : next data block id or -1
// [6] prev_block : previous data block id or -1
// [7] reserved
// [8] reserved
// [9] reserved

struct Block {
    std::array<int32_t, BLOCK_HEADER_INTS> hdr{};
    std::vector<uint8_t> payload;

    Block() {
        payload.resize(BLOCK_SIZE_BYTES - BLOCK_HEADER_BYTES);
    }
};

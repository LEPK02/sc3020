#pragma once
#include <vector>
#include <cstdint>
#include <unordered_map>
#include <queue>
#include <cstring>
#include "bptree.hpp"   // for PageId, RecPtr, LeafNode, InternalNode
#include "index_disk.hpp"  // for BLOCK_SIZE_BYTES

// node type constants for serialization
static constexpr uint8_t T_INTERNAL = 0;
static constexpr uint8_t T_LEAF     = 1;

// Codec for packing/unpacking tree nodes into disk pages
class IndexPageCodec {
public:

    // Pack a leaf node into a raw page (8192 bytes)
    static void pack_leaf_page(const LeafNode& leaf, std::vector<uint8_t>& page);

    // Pack an internal node into a raw page (8192 bytes)
    static void pack_internal_page(const InternalNode& node,
                                   std::vector<uint8_t>& page);

    static void unpack_leaf_page(const std::vector<uint8_t>& page, uint32_t nkeys, LeafNode& leaf);
    static void unpack_internal_page(const std::vector<uint8_t>& page, uint32_t nkeys, InternalNode& node);
};

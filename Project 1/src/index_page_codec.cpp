#include "index_page_codec.hpp"

void IndexPageCodec::pack_leaf_page(const LeafNode& leaf, std::vector<uint8_t>& page) {
    const size_t n = leaf.keys.size();
    if (leaf.ptrs.size() != n + 1)
        throw std::logic_error("pack_leaf_page: leaf ptrs != keys+1");
    if (!leaf.ptrs.empty() && !is_link(leaf.ptrs.back()))
        throw std::logic_error("pack_leaf_page: last ptr must be link");

    page.assign(BLOCK_SIZE_BYTES, 0);
    size_t off = 0;

    for (size_t i = 0; i < n; ++i) {
        std::memcpy(page.data()+off, &leaf.ptrs[i], sizeof(RecPtr)); off += sizeof(RecPtr);
        std::memcpy(page.data()+off, &leaf.keys[i], sizeof(float));  off += sizeof(float);
    }
    // final ptr (link)
    std::memcpy(page.data()+off, &leaf.ptrs[n], sizeof(RecPtr));
}

void IndexPageCodec::pack_internal_page(const InternalNode& node, std::vector<uint8_t>& page) {
    const size_t n = node.keys.size();
    if (node.children.size() != n + 1)
        throw std::logic_error("pack_internal_page: children != keys+1");

    page.assign(BLOCK_SIZE_BYTES, 0);
    size_t off = 0;

    // c0
    std::memcpy(page.data()+off, &node.children[0], sizeof(PageId)); off += sizeof(PageId);
    // (k_i, c_{i+1})
    for (size_t i = 0; i < n; ++i) {
        std::memcpy(page.data()+off, &node.keys[i], sizeof(float));        off += sizeof(float);
        std::memcpy(page.data()+off, &node.children[i+1], sizeof(PageId)); off += sizeof(PageId);
    }
}

void IndexPageCodec::unpack_leaf_page(const std::vector<uint8_t>& page, uint32_t nkeys, LeafNode& leaf) {
    leaf.keys.clear();
    leaf.ptrs.clear();

    size_t off = 0;
    leaf.keys.resize(nkeys);
    leaf.ptrs.resize(nkeys + 1);

    for (uint32_t i = 0; i < nkeys; ++i) {
        std::memcpy(&leaf.ptrs[i], page.data()+off, sizeof(RecPtr)); off += sizeof(RecPtr);
        std::memcpy(&leaf.keys[i], page.data()+off, sizeof(float));  off += sizeof(float);
    }

    if (off + sizeof(RecPtr) <= page.size()) {
        std::memcpy(&leaf.ptrs[nkeys], page.data()+off, sizeof(RecPtr));
    } else {
        leaf.ptrs[nkeys] = make_link(PID_NIL);
    }

    // Normalize: if the on-disk stored a plain pid, wrap it.
    if (!is_link(leaf.ptrs.back())) {
        PageId pid = PageId(leaf.ptrs.back() & 0xFFFFFFFFu);
        leaf.ptrs.back() = make_link(pid);
    }
}

void IndexPageCodec::unpack_internal_page(const std::vector<uint8_t>& page, uint32_t nkeys, InternalNode& node) {
    node.keys.clear();
    node.children.clear();

    size_t off = 0;
    node.keys.resize(nkeys);
    node.children.resize(nkeys + 1);

    // c0
    std::memcpy(&node.children[0], page.data()+off, sizeof(PageId)); off += sizeof(PageId);
    // (k_i, c_{i+1})
    for (uint32_t i = 0; i < nkeys; ++i) {
        std::memcpy(&node.keys[i], page.data()+off, sizeof(float));        off += sizeof(float);
        std::memcpy(&node.children[i+1], page.data()+off, sizeof(PageId)); off += sizeof(PageId);
    }
}
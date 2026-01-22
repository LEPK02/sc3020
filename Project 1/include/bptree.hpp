#pragma once
#include <cstdint>
#include "index_disk.hpp"
#include "db_disk.hpp"
#include "record.hpp"
#include "block.hpp"
#include <vector>
#include <cstring>
#include <stdexcept>
#include <iostream>
#include <limits>
#include <algorithm>

// ---------------- Types & capacity helpers ----------------
using PageId = uint32_t;
using RecPtr = uint64_t;

static constexpr PageId PID_NIL = std::numeric_limits<PageId>::max();

// make RecPtr from (block_id, slot)
inline RecPtr   make_recptr(uint32_t block_id, uint32_t slot) { return (uint64_t(block_id) << 32) | uint64_t(slot); }

// get block_id and slot from RecPtr
inline uint32_t recptr_block(RecPtr p) { return uint32_t(p >> 32); }
inline uint32_t recptr_slot(RecPtr p)  { return uint32_t(p & 0xFFFFFFFFu); }

inline uint32_t compute_leaf_capacity(uint32_t page_bytes = BLOCK_SIZE_BYTES) {
    const uint32_t PTR = 8;    // RecPtr
    const uint32_t KEY = 4;    // float
    // leaf payload layout: p0,k0, p1,k1, ... p(n-1),k(n-1), p(n)   => bytes = n*(PTR+KEY) + PTR
    // We keep exactly keys.size()+1 pointers in memory, so use the same bound here:
    // Solve n*(PTR+KEY) + PTR <= page_bytes  =>  n <= floor((page_bytes - PTR)/(PTR+KEY))
    if (page_bytes <= PTR) return 1;
    return (page_bytes - PTR) / (PTR + KEY);   // for 8192 => floor((8192-8)/12) = 682
}

inline uint32_t compute_internal_order(uint32_t page_bytes = BLOCK_SIZE_BYTES) {
    // Internal page payload layout: c0, k0, c1, k1, ... k(m-1), c(m)
    // children are PageId (4B), keys are float (4B): bytes = 4*m + 4*(m-1) = 8*m - 4
    // 8*m - 4 <= page_bytes  =>  m <= floor((page_bytes + 4)/8)
    return (page_bytes + 4) / 8;               // for 8192 => 1024
}

// ---------------- Leaf next-link encoding in the last RecPtr slot ----------------
// High 32 bits = 0xFFFFFFFF signals "this is a leaf link"; low 32 = page id
inline RecPtr make_link(PageId pid) { return (RecPtr(0xFFFFFFFFu) << 32) | RecPtr(pid); }
inline bool   is_link(RecPtr p)     { return (uint32_t)(p >> 32) == 0xFFFFFFFFu; }
inline PageId link_target(RecPtr p) { return (PageId)(p & 0xFFFFFFFFu); } // return PageId given a link RecPtr

// ---------------- Node shapes (no per-node headers) ----------------
enum class Kind { Leaf, Internal };

struct LeafNode {
    // Invariant: ptrs.size() == keys.size() + 1 (last is next-leaf link via make_link())
    std::vector<float>  keys;   // n
    std::vector<RecPtr> ptrs;   // n+1
    PageId              parent = PID_NIL;
};

// Can't store ptrs of children directly because will be lost in memory.
struct InternalNode {
    // Invariant: children.size() == keys.size() + 1
    std::vector<float>  keys;     // m
    std::vector<PageId> children; // m+1
    PageId              parent = PID_NIL;
};

// ---------------- B+ tree (in-memory) ----------------
class BPlusTree {
public:
    // n_internal: max children per internal node (order M)
    // L_leaf:     max key–ptr entries per leaf (capacity L)
    BPlusTree(uint32_t n_internal, uint32_t L_leaf)
        : M_(n_internal), L_(L_leaf) {}

    explicit BPlusTree(const std::string& index_path);

    void insert(float key, RecPtr ptr);

    // sanity test for first position >= key inside a leaf
    bool find_ge(float key, PageId& leaf_id, size_t& pos) const;
    
    // Return all RecPtrs in key order with key > lo
    std::vector<std::pair<float, RecPtr>> pairs_gt(float lo) const;

    // accessors
    PageId root() const { return root_; }
    bool   is_leaf(PageId id) const { return kinds_.at(id) == Kind::Leaf; }
    const LeafNode&     leaf(PageId id)     const { return leaves_.at(id); }
    const InternalNode& internal(PageId id) const { return internals_.at(id); }

    // diagnostics
    void report_tree(bool verbose) const;

    // save
    void save(const std::string& index_path) const;

    // delete a (key,ptr) from the tree; return true if found and deleted
    bool erase(float key, RecPtr ptr, uint32_t& index_nodes_accessed);
    
    size_t count_nodes() const {
        return next_id_ - 1; // IDs start at 1, so subtract 1
    }

    size_t height() const {
        if (root_ == PID_NIL) return 0;

        size_t h = 0;
        PageId cur = root_;
        while (true) {
            ++h;
            if (kinds_[cur] == Kind::Leaf) break;
            cur = internals_[cur].children.front(); // go down the leftmost child
        }
        return h;
    }

    std::vector<float> root_keys() const {
        if (root_ == PID_NIL) return {};
        if (kinds_[root_] == Kind::Leaf) return leaves_[root_].keys;
        return internals_[root_].keys;
    }

private:
    // ----- params
    uint32_t M_; // max children in internal
    uint32_t L_; // max entries in leaf

    // ----- storage
    PageId next_id_ = 1;
    PageId root_    = PID_NIL;

    std::vector<Kind>         kinds_;      // by PageId
    std::vector<LeafNode>     leaves_;     // parallel to kinds_
    std::vector<InternalNode> internals_;  // parallel to kinds_

    // ----- helpers
    // For leaves: first >= key
    static size_t lb_pos(const std::vector<float>& v, float key) {
        return std::lower_bound(v.begin(), v.end(), key) - v.begin();
    }

    void ensure_capacity_for(PageId id) {
        if (id >= kinds_.size()) {
            kinds_.resize(id + 1, Kind::Leaf);
            leaves_.resize(id + 1);
            internals_.resize(id + 1);
        }
    }

    PageId new_leaf() {
        PageId id = next_id_++;
        ensure_capacity_for(id);
        kinds_[id] = Kind::Leaf;
        leaves_[id] = LeafNode{};
        return id;
    }
    PageId new_internal() {
        PageId id = next_id_++;
        ensure_capacity_for(id);
        kinds_[id] = Kind::Internal;
        internals_[id] = InternalNode{};
        return id;
    }

    PageId find_leaf(float key) const {
        if (root_ == PID_NIL) {
            // std::cerr << "Empty tree\n";
            return PID_NIL;
        }
        PageId cur = root_;
        while (kinds_[cur] == Kind::Internal) {
            const auto& in = internals_[cur];
            size_t i = lb_pos(in.keys, key);          // child index in [0..m]
            // std::cerr << "Internal Page " << cur << " i value: " << i << "\n";
            cur = in.children[i];
        }
        auto& L = leaves_[cur];
        // std::cerr << "Leaf Page " << cur << "\n";
        // std::cerr << "Leaf ptrs size: " << L.ptrs.size() << "\n";
        // std::cerr << "Leaf keys size: " << L.keys.size() << "\n";
        return cur;
    }

    void insert_into_leaf(PageId leaf, float key, RecPtr ptr) {
        auto& L = leaves_[leaf];
        if (L.ptrs.size() != L.keys.size() + 1) {
            throw std::logic_error("leaf ptrs/keys invariant broken");
        }

        size_t pos = lb_pos(L.keys, key);

        L.keys.insert(L.keys.begin() + pos, key);
        L.ptrs.insert(L.ptrs.begin() + pos, ptr);
    }

    void split_leaf(PageId leaf, PageId& right, float& sep_key) {
        // Move out before any potential reallocation
        auto oldKeys = std::move(leaves_[leaf].keys);
        auto oldPtrs = std::move(leaves_[leaf].ptrs);   // size = N + 1

        const size_t N = oldKeys.size();                // > L_
        const size_t left_keep = (N + 1) / 2;           // ceil(N/2)

        right = new_leaf(); // may reallocate vectors

        // Re-acquire references after possible reallocation
        auto& L = leaves_[leaf];
        auto& R = leaves_[right];

        // Keys
        L.keys.assign(oldKeys.begin(), oldKeys.begin() + left_keep);
        R.keys.assign(oldKeys.begin() + left_keep, oldKeys.end());

        // Ptrs: oldPtrs = p0 .. pN (N+1 items)
        // Left keeps p0 .. p_left_keep; last becomes link→right
        L.ptrs.assign(oldPtrs.begin(), oldPtrs.begin() + left_keep + 1);
        L.ptrs.back() = make_link(right);

        // Right keeps p_left_keep .. pN  (aligns with R.keys.front() == oldKeys[left_keep])
        R.ptrs.assign(oldPtrs.begin() + left_keep, oldPtrs.end());

        // Separator
        sep_key = R.keys.front(); // IMPT first key in right
    }

    // called after splitting a child (leaf or internal), where 'left' is the original node,
    // 'right' is the new sibling, and sep_key is the key to promote into the parent
    void insert_into_parent(PageId left, float sep_key, PageId right) {
        if (left == root_) {
            // new root
            PageId r = new_internal();
            auto& R = internals_[r];
            R.children = { left, right };
            R.keys     = { sep_key };
            root_ = r;
            // set parents
            if (kinds_[left] == Kind::Leaf)  leaves_[left].parent  = r;
            else                              internals_[left].parent = r;
            if (kinds_[right] == Kind::Leaf) leaves_[right].parent = r;
            else                              internals_[right].parent = r;
            return;
        }

        // find parent
        PageId parent = (kinds_[left] == Kind::Leaf) ? leaves_[left].parent
                                                     : internals_[left].parent;
        auto& P = internals_[parent];

        // find left position
        size_t pos = 0;
        while (pos < P.children.size() && P.children[pos] != left) ++pos;
        if (pos == P.children.size())
            throw std::logic_error("parent-child relationship broken");

        // insert (sep_key, right) after 'left'
        P.keys.insert(P.keys.begin() + pos, sep_key); // don't need to +1 since #keys = #children-1
        P.children.insert(P.children.begin() + pos + 1, right);
        // set right parent
        if (kinds_[right] == Kind::Leaf)  leaves_[right].parent  = parent;
        else                               internals_[right].parent = parent;

        // overflow? split & promote recursively
        if (P.children.size() > M_) {
            const size_t m  = P.children.size();     // > M_
            const size_t mid_children = (m + 1) / 2; // ceil(m/2)
            const size_t promote_idx  = mid_children - 1;

            // Capture the promote key BEFORE moving P.keys/P.children
            float promote = P.keys[promote_idx];

            auto oldChildren = std::move(P.children);
            auto oldKeys     = std::move(P.keys);

            PageId new_right = new_internal();

            auto& N  = internals_[parent];
            auto& R2 = internals_[new_right];

            // ---- RIGHT side (same as you had)
            R2.children.assign(oldChildren.begin() + mid_children, oldChildren.end());
            R2.keys.assign(oldKeys.begin() + promote_idx + 1, oldKeys.end());

            // ---- LEFT side (FIX: assign, not resize)
            N.children.assign(oldChildren.begin(), oldChildren.begin() + mid_children);
            N.keys.assign(oldKeys.begin(), oldKeys.begin() + promote_idx);

            // Update parents for children that moved to the new right
            for (PageId c : R2.children) {
                if (kinds_[c] == Kind::Leaf)  leaves_[c].parent   = new_right;
                else                          internals_[c].parent = new_right;
            }

            // Recurse promote into grandparent
            insert_into_parent(parent, promote, new_right);
        }
    }

    // DELETE helpers
    // Min occupancy rules
    uint32_t min_leaf_load()   const { return (L_ + 1) / 2; }          // ceil(L/2)
    uint32_t min_internal_deg()const { return (M_ + 1) / 2; }          // ceil(M/2)

    // Find leaf and save the root toleaf path (all PageIds, including root and the leaf)
    PageId find_leaf_with_path(float key, std::vector<PageId>& path, uint32_t& idx_hits) const {
        if (root_ == PID_NIL) return PID_NIL;
        PageId cur = root_;
        path.clear();
        while (true) {
            path.push_back(cur);
            ++idx_hits; // count node access
            if (kinds_[cur] == Kind::Leaf) return cur;
            const auto& in = internals_[cur];
            size_t i = lb_pos(in.keys, key);
            if (i > in.keys.size()) i = in.keys.size();
            cur = in.children[i];
        }
    }

    size_t remove_from_leaf(PageId leaf, float key, RecPtr ptr) {
        auto& L = leaves_[leaf];

        if (L.ptrs.size() != L.keys.size() + 1)
            throw std::logic_error("leaf ptrs/keys invariant broken");

        // Lower_bound to first key >= key
        size_t pos = lb_pos(L.keys, key);
        if (pos == L.keys.size()) return SIZE_MAX;

        // Scan only the equal-key run to find exact ptr
        while (pos < L.keys.size() && L.keys[pos] == key) {
            if (L.ptrs[pos] == ptr) {
                // Remove the (key,ptr) pair; leave the leaf-link at back untouched
                L.keys.erase(L.keys.begin() + pos);
                L.ptrs.erase(L.ptrs.begin() + pos);

                if (L.ptrs.size() != L.keys.size() + 1)
                    throw std::logic_error("leaf ptrs/keys invariant broken after erase");
                return pos;
            }
            ++pos;
        }
        return SIZE_MAX;
    }

    // After a child’s first key changed (or a child got merged), refresh the parent separator
    void refresh_parent_separator(PageId parent, size_t idx_in_parent) {
        // parent keys separate children: ... c[idx_in_parent], key[idx_in_parent], c[idx_in_parent+1] ...
        // The separator key should equal the FIRST KEY of the right child (c[idx_in_parent+1]).
        if (kinds_[parent] != Kind::Internal) return;
        auto& P = internals_[parent];
        if (idx_in_parent >= P.keys.size()) return; // only defined for separators between children
        PageId right = P.children[idx_in_parent + 1];
        if (kinds_[right] == Kind::Leaf) {
            const auto& R = leaves_[right];
            if (!R.keys.empty()) P.keys[idx_in_parent] = R.keys.front();
        } else {
            const auto& R = internals_[right];
            // For internal nodes, the separator can be taken as the leftmost key in the right subtree.
            // We can approximate by taking R.keys.front() if exists.
            if (!R.keys.empty()) P.keys[idx_in_parent] = R.keys.front();
        }
    }

    // Try to borrow one entry from left or right leaf sibling; otherwise return false.
    // parent must be an internal node; child_idx is the index of 'leaf' within parent.children.
    bool rebalance_leaf_by_borrow(PageId leaf, PageId parent, size_t child_idx) {
        auto& P = internals_[parent];
        auto& L = leaves_[leaf];
        const uint32_t minLoad = min_leaf_load();

        // Try left sibling
        if (child_idx > 0) {
            PageId leftId = P.children[child_idx - 1];
            if (kinds_[leftId] == Kind::Leaf) {
                auto& LS = leaves_[leftId];
                if (LS.keys.size() > minLoad) {
                    // Move last from LS to front of L
                    L.keys.insert(L.keys.begin(), LS.keys.back());
                    // ptrs: insert the matching ptr just before L.ptrs.front()
                    L.ptrs.insert(L.ptrs.begin(), LS.ptrs[LS.ptrs.size() - 2]);
                    // Remove from LS (but keep LS.ptrs.back() as leaf-link)
                    LS.keys.pop_back();
                    LS.ptrs.erase(LS.ptrs.end() - 2);
                    // Update separator between LS and L
                    refresh_parent_separator(parent, child_idx - 1);
                    return true;
                }
            }
        }

        // Try right sibling
        if (child_idx + 1 < P.children.size()) {
            PageId rightId = P.children[child_idx + 1];
            if (kinds_[rightId] == Kind::Leaf) {
                auto& RS = leaves_[rightId];
                if (RS.keys.size() > minLoad) {
                    // Move first from RS to end of L
                    L.keys.push_back(RS.keys.front());
                    L.ptrs.insert(L.ptrs.end() - 1, RS.ptrs.front()); // insert before L's leaf-link
                    // Remove from RS
                    RS.keys.erase(RS.keys.begin());
                    RS.ptrs.erase(RS.ptrs.begin());
                    // Update separator between L and RS
                    refresh_parent_separator(parent, child_idx);
                    return true;
                }
            }
        }

        return false;
    }

    // Merge leaf with a sibling; returns the PageId of the SURVIVOR leaf.
    // After merge, parent must drop one child and one separator key.
    // child_idx is index of 'leaf' in parent.children BEFORE merge.
    PageId merge_leaf_with_sibling(PageId leaf, PageId parent, size_t child_idx) {
        auto& P = internals_[parent];
        auto& L = leaves_[leaf];

        // Prefer merging into left sibling if exists; else into right
        if (child_idx > 0) {
            PageId leftId = P.children[child_idx - 1];
            auto& LS = leaves_[leftId];

            // Append L into LS (maintain LS ptrs last as leaf-link)
            // LS: ... keys, ptrs..., [link]
            // L : ... keys, ptrs..., [link to next]
            // We want LS.link -> right-of-L, and LS keys+ptrs include L's content.
            LS.keys.insert(LS.keys.end(), L.keys.begin(), L.keys.end());
            // Append L.ptrs except its first (which aligns with first key)?? Careful:
            // In our representation: ptrs.size() == keys.size()+1; the last is the leaf link.
            // We need to append L.ptrs but drop the FIRST ptr because LS already ends with a leaf-link, not a data ptr.
            // A simpler way: remove LS's leaf-link first, then append ALL L.ptrs, then set LS's leaf-link to L's link.
            RecPtr L_link = L.ptrs.back();
            LS.ptrs.pop_back(); // remove LS link
            LS.ptrs.insert(LS.ptrs.end(), L.ptrs.begin(), L.ptrs.end() - 1); // all data ptrs
            LS.ptrs.push_back(L_link); // new link

            // Update parent: remove child at child_idx and its left separator
            // The separator between LS (idx-1) and L (idx) is P.keys[child_idx-1]
            P.children.erase(P.children.begin() + child_idx);
            P.keys.erase(P.keys.begin() + child_idx - 1);
            return leftId;
        } else {
            // Merge into right sibling
            PageId rightId = P.children[child_idx + 1];
            auto& RS = leaves_[rightId];

            // Prepend L into RS
            // Capture RS link; we will rebuild RS.ptrs by prepending L.
            RecPtr RS_link = RS.ptrs.back();

            // Build new RS keys/ptrs:
            std::vector<float>  newKeys;
            std::vector<RecPtr> newPtrs;

            newKeys.reserve(L.keys.size() + RS.keys.size());
            newPtrs.reserve(L.ptrs.size() + RS.ptrs.size() - 1);

            // Start with L
            newKeys.insert(newKeys.end(), L.keys.begin(), L.keys.end());
            newPtrs.insert(newPtrs.end(), L.ptrs.begin(), L.ptrs.end() - 1); // drop L link

            // Then RS
            newKeys.insert(newKeys.end(), RS.keys.begin(), RS.keys.end());
            newPtrs.insert(newPtrs.end(), RS.ptrs.begin(), RS.ptrs.end() - 1); // drop RS link

            RS.keys.swap(newKeys);
            RS.ptrs.swap(newPtrs);
            RS.ptrs.push_back(RS_link); // restore link

            // Update parent: remove left child (leaf) and the separator at child_idx
            P.children.erase(P.children.begin() + child_idx);
            P.keys.erase(P.keys.begin() + child_idx);
            return rightId;
        }
    }

    // Fix internal underflow by borrow/merge; 'node' is an INTERNAL child that underflowed; path includes parent.
    void fix_internal_underflow(PageId node, PageId parent, size_t child_idx) {
        auto& P = internals_[parent];
        auto& N = internals_[node];
        const uint32_t minDeg = min_internal_deg();

        // Try borrow from left
        if (child_idx > 0) {
            PageId leftId = P.children[child_idx - 1];
            if (kinds_[leftId] == Kind::Internal) {
                auto& LS = internals_[leftId];
                if (LS.children.size() > minDeg) {
                    // Rotate: bring P.keys[child_idx-1] down into N, move LS's last child/key up
                    // Move P key to N as first key
                    N.keys.insert(N.keys.begin(), P.keys[child_idx - 1]);
                    // Move LS last child to N front
                    PageId movedChild = LS.children.back(); LS.children.pop_back();
                    N.children.insert(N.children.begin(), movedChild);
                    // Move LS last key up to parent
                    float movedKey = LS.keys.back(); LS.keys.pop_back();
                    P.keys[child_idx - 1] = movedKey;
                    // Fix parent pointer of moved child
                    if (kinds_[movedChild] == Kind::Leaf) leaves_[movedChild].parent = node;
                    else                                  internals_[movedChild].parent = node;
                    return;
                }
            }
        }

        // Try borrow from right
        if (child_idx + 1 < P.children.size()) {
            PageId rightId = P.children[child_idx + 1];
            if (kinds_[rightId] == Kind::Internal) {
                auto& RS = internals_[rightId];
                if (RS.children.size() > minDeg) {
                    // Rotate opposite: bring P.keys[child_idx] down into N (as last key)
                    N.keys.push_back(P.keys[child_idx]);
                    // Move RS first child to N end
                    PageId movedChild = RS.children.front(); RS.children.erase(RS.children.begin());
                    N.children.push_back(movedChild);
                    // Move RS first key up to parent
                    float movedKey = RS.keys.front(); RS.keys.erase(RS.keys.begin());
                    P.keys[child_idx] = movedKey;
                    if (kinds_[movedChild] == Kind::Leaf) leaves_[movedChild].parent = node;
                    else                                  internals_[movedChild].parent = node;
                    return;
                }
            }
        }

        // Merge with sibling
        if (child_idx > 0) {
            // Merge node into left sibling
            PageId leftId = P.children[child_idx - 1];
            auto& LS = internals_[leftId];
            // Pull separator key down
            LS.keys.push_back(P.keys[child_idx - 1]);
            // Append N's keys/children
            LS.keys.insert(LS.keys.end(), N.keys.begin(), N.keys.end());
            for (PageId c : N.children) {
                if (kinds_[c] == Kind::Leaf) leaves_[c].parent = leftId;
                else                         internals_[c].parent = leftId;
            }
            LS.children.insert(LS.children.end(), N.children.begin(), N.children.end());
            // Remove node from parent
            P.children.erase(P.children.begin() + child_idx);
            P.keys.erase(P.keys.begin() + child_idx - 1);
        } else {
            // Merge right sibling into node
            PageId rightId = P.children[child_idx + 1];
            auto& RS = internals_[rightId];
            // Pull separator down
            N.keys.push_back(P.keys[child_idx]);
            // Append RS
            N.keys.insert(N.keys.end(), RS.keys.begin(), RS.keys.end());
            for (PageId c : RS.children) {
                if (kinds_[c] == Kind::Leaf) leaves_[c].parent = node;
                else                         internals_[c].parent = node;
            }
            N.children.insert(N.children.end(), RS.children.begin(), RS.children.end());
            // Remove right sibling
            P.children.erase(P.children.begin() + child_idx + 1);
            P.keys.erase(P.keys.begin() + child_idx);
        }
    }

    void maybe_shrink_root() {
        while (root_ != PID_NIL && kinds_[root_] == Kind::Internal) {
            auto& R = internals_[root_];
            if (R.children.size() == 0) {
                // Pathological/defensive: empty internal → empty tree
                root_ = PID_NIL;
                return;
            }
            if (R.children.size() > 1) {
                // Proper internal root
                return;
            }
            // Single child → promote it
            PageId only = R.children[0];
            root_ = only;
            if (kinds_[only] == Kind::Leaf) {
                leaves_[only].parent = PID_NIL;
            } else {
                internals_[only].parent = PID_NIL;
            }
            // loop continues in case the new root is also an internal with a single child
        }
    }

};

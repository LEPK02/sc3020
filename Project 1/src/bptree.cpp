#include "bptree.hpp"
#include <iostream>
#include <queue>
#include <index_page_codec.hpp>

// TASK 2

void BPlusTree::insert(float key, RecPtr ptr) {
    if (root() == PID_NIL) {
        PageId r = new_leaf();
        auto& L = leaves_[r];
        L.keys.push_back(key);
        L.ptrs.push_back(ptr);
        L.ptrs.push_back(make_link(PID_NIL));   // p(n+1) = null link for now
        root_ = r; // set new root
        std::cerr << "Created new root " << root_ << "\n";
        return;
    }
    
    // DEBUG
    // for (PageId id = 1; id < next_id_; ++id) {
    //     if (kinds_[id] == Kind::Leaf) {
    //         const auto& L = leaves_[id];
    //         std::cerr << "Leaf " << id << " keys size: " << L.keys.size() << " ptrs size: " << L.ptrs.size() << "\n";
    //     } else {
    //         const auto& N = internals_[id];
    //         std::cerr << "Internal " << id << " keys size: " << N.keys.size() << " children size: " << N.children.size() << "\n";
    //     }
    // }

    PageId lf = find_leaf(key);
    insert_into_leaf(lf, key, ptr);

    
    auto& L = leaves_[lf];
    if (L.keys.size() > L_) {
        // std::cerr << "Size too big " << L.keys.size() << "\n";
        PageId right; float sep;
        split_leaf(lf, right, sep);
        insert_into_parent(lf, sep, right);
    }
}

void BPlusTree::report_tree(bool verbose) const {
    std::cout << "--- B+ Tree Report ---\n";
    std::cout << "Root page id:    " << root() << "\n";

    if (root() == PID_NIL) {
        std::cout << "Height (levels): 0\nTotal nodes: 0\nLeaf nodes: 0\n";
        std::cout << "Allocated nodes: 0\nUnreachable (orphans): 0\n";
        return;
    }

    // visited by page id (so we can detect unreachable/orphan nodes later)
    std::vector<char> visited(next_id_, 0);

    size_t height = 0;
    size_t reachable_nodes = 0, reachable_leaves = 0;

    std::queue<PageId> q;
    q.push(root());
    visited[root()] = 1;

    while (!q.empty()) {
        size_t level_sz = q.size();
        ++height;
        for (size_t i = 0; i < level_sz; ++i) {
            PageId id = q.front(); q.pop();
            ++reachable_nodes;

            if (is_leaf(id)) {
                ++reachable_leaves;
            } else {
                const auto& in = internal(id);
                // (optional sanity) ensure internal invariant
                // assert(in.children.size() == in.keys.size() + 1);
                for (PageId c : in.children) {
                    if (c != PID_NIL && !visited[c]) {
                        visited[c] = 1;
                        q.push(c);
                    }
                }
            }
        }
    }

    // Count all allocated nodes (anything that exists in kinds_ as leaf/internal)
    size_t allocated_nodes = 0;
    for (PageId id = 1; id < (PageId)kinds_.size(); ++id) { // page 0 is file header
        if (kinds_[id] == Kind::Leaf || kinds_[id] == Kind::Internal)
            ++allocated_nodes;
    }

    // Orphans are allocated but not reachable from root
    size_t orphans = 0;
    for (PageId id = 1; id < (PageId)visited.size(); ++id) {
        if (!visited[id] && (kinds_[id] == Kind::Leaf || kinds_[id] == Kind::Internal))
            ++orphans;
    }

    std::cout << "Height (levels): " << height           << "\n";
    std::cout << "Total nodes:     " << reachable_nodes  << " (reachable)\n";
    std::cout << "Leaf nodes:      " << reachable_leaves << " (reachable)\n";
    std::cout << "Allocated nodes: " << allocated_nodes  << "\n";
    std::cout << "Unreachable (orphans): " << orphans    << "\n";

    if (verbose) {
        std::cout << "\n--- Tree Structure ---\n";
        std::queue<std::pair<PageId,size_t>> qq; 
        qq.push({root(),0});
        size_t current_level = 0;

        while (!qq.empty()) {
            auto [id, level] = qq.front(); 
            qq.pop();

            if (level != current_level) {
                std::cout << "\n"; 
                current_level = level;
            }

            if (is_leaf(id)) {
                const auto& L = leaf(id);
                std::cout << "[Leaf#" << id << " ";
                for (auto k : L.keys) std::cout << k << ",";
                std::cout << "]  ";
            } else {
                const auto& N = internal(id);
                std::cout << "(Int#" << id << " ";
                for (auto k : N.keys) std::cout << k << ",";
                std::cout << ")  ";
                for (auto c : N.children) qq.push({c, level+1});
            }
        }
        std::cout << "\n";
    }
}

void BPlusTree::save(const std::string& index_path) const {
    IndexDisk idx(index_path);

    // Empty index => header only
    if (root_ == PID_NIL) {
        std::vector<uint8_t> pg0(BLOCK_SIZE_BYTES, 0);
        IndexHdr hdr{0x49525458u, 1u, 0xFFFFFFFFu, 0u};
        std::memcpy(pg0.data(), &hdr, sizeof(hdr));
        idx.write_page(0, pg0);
        return;
    }

    // keep PIDs stable. Assume vectors are indexed by PID (0 reserved).
    // max_pid is the last slot in your arrays.
    const uint32_t max_pid = (kinds_.empty() ? 0u : (uint32_t)kinds_.size() - 1u);

    // Build header directories for pages 1..max_pid
    std::vector<uint8_t>  type_dir(max_pid + 1, T_INTERNAL); // default, will set per kind
    std::vector<uint32_t> nkeys(max_pid + 1, 0);

    // Write every page by its own PID
    for (PageId pid = 1; pid <= max_pid; ++pid) {
        std::vector<uint8_t> page;

        if (kinds_[pid] == Kind::Leaf) {
            const auto& L = leaves_[pid];
            if (L.ptrs.size() != L.keys.size() + 1)
                throw std::logic_error("save: leaf ptrs != keys+1");
            if (!is_link(L.ptrs.back()))
                throw std::logic_error("save: leaf last ptr is not a link");

            IndexPageCodec::pack_leaf_page(L, page);
            idx.write_page(pid, page);
            type_dir[pid] = T_LEAF;
            nkeys[pid]    = (uint32_t)L.keys.size();

        } else { // Internal
            const auto& N = internals_[pid];
            if (N.children.size() != N.keys.size() + 1)
                throw std::logic_error("save: internal children != keys+1");
            for (PageId c : N.children) {
                if (c == PID_NIL) throw std::logic_error("save: internal child is NIL");
                if (c >= kinds_.size())
                    throw std::logic_error("save: internal child PID out of range");
                PageId pback = (kinds_[c] == Kind::Leaf) ? leaves_[c].parent : internals_[c].parent;
                if (pback != pid)
                    throw std::logic_error("save: child.parent mismatch");
            }

            IndexPageCodec::pack_internal_page(N, page);
            idx.write_page(pid, page);
            type_dir[pid] = T_INTERNAL;
            nkeys[pid]    = (uint32_t)N.keys.size();
        }
    }

    // Header page (pid 0)
    std::vector<uint8_t> pg0(BLOCK_SIZE_BYTES, 0);
    IndexHdr hdr{0x49525458u, 1u, root_, max_pid};
    std::memcpy(pg0.data(), &hdr, sizeof(hdr));

    size_t off = sizeof(hdr);
    // type_dir for 1..max_pid
    if (off + max_pid > BLOCK_SIZE_BYTES)
        throw std::runtime_error("type_dir too large");
    std::memcpy(pg0.data() + off, type_dir.data() + 1, max_pid);
    off += max_pid;

    // nkeys for 1..max_pid
    const size_t nkeys_bytes = size_t(max_pid) * sizeof(uint32_t);
    // DEBUG 
    // std::cerr << "off + nkeys bytes: " << off + nkeys_bytes << "\n";
    if (off + nkeys_bytes > BLOCK_SIZE_BYTES)
        throw std::runtime_error("nkeys too large");
    std::memcpy(pg0.data() + off, nkeys.data() + 1, nkeys_bytes);

    idx.write_page(0, pg0);

    std::cout << "Wrote B+ index (stable PIDs) to: " << index_path << "\n";
}

// TASK 3

BPlusTree::BPlusTree(const std::string& index_path)
    : M_(compute_internal_order(BLOCK_SIZE_BYTES)),
      L_(compute_leaf_capacity(BLOCK_SIZE_BYTES)) {

    IndexDisk idx(index_path);

    // Read header page
    std::vector<uint8_t> pg0;
    idx.read_page(0, pg0);

    IndexHdr hdr{};
    std::memcpy(&hdr, pg0.data(), sizeof(hdr));
    if (hdr.magic != 0x49525458u)
        throw std::runtime_error("Invalid index file (magic)");

    const uint32_t page_count = hdr.page_count;
    const PageId   root_pid   = hdr.root_pid;

    // Read type_dir and nkeys
    size_t off = sizeof(hdr);
    std::vector<uint8_t>  type_dir(page_count + 1, 0); // 1..page_count
    std::vector<uint32_t> nkeys(page_count + 1, 0);

    std::memcpy(type_dir.data() + 1, pg0.data() + off, page_count);
    off += page_count;
    std::memcpy(nkeys.data() + 1, pg0.data() + off, page_count * sizeof(uint32_t));

    // Pre-allocate node slots so PIDs == PageIds in-memory
    // TODO prob wrong
    next_id_ = 1; // create nodes 1..page_count
    kinds_.resize(page_count + 1, Kind::Leaf);
    leaves_.resize(page_count + 1);
    internals_.resize(page_count + 1);

    for (uint32_t pid = 1; pid <= page_count; ++pid) {
        kinds_[pid] = (type_dir[pid] == 1) ? Kind::Leaf : Kind::Internal;
    }

    // Unpack each page into its node
    for (uint32_t pid = 1; pid <= page_count; ++pid) {
        std::vector<uint8_t> page;
        idx.read_page(pid, page);

        uint32_t nk = nkeys[pid];
        if (kinds_[pid] == Kind::Leaf) {
            auto& L = leaves_[pid];
            IndexPageCodec::unpack_leaf_page(page, nk, L);
        } else {
            auto& N = internals_[pid];
            IndexPageCodec::unpack_internal_page(page, nk, N);
        }
    }

    // Root and next_id_
    root_   = root_pid;
    next_id_ = page_count + 1;
}

bool BPlusTree::find_ge(float key, PageId& leaf_id, size_t& pos) const {
    leaf_id = find_leaf(key);
    if (leaf_id == PID_NIL) return false;
    const auto& L = leaves_[leaf_id];
    pos = lb_pos(L.keys, key);
    return true;
}

std::vector<std::pair<float, RecPtr>> BPlusTree::pairs_gt(float lo) const {
    std::vector<std::pair<float, RecPtr>> out;
    if (root_ == PID_NIL) return out;

    // Find starting leaf/pos
    PageId leaf; size_t pos;
    if (!find_ge(lo, leaf, pos)) return out;

    // Scan current leaf
    const auto* L = &leaves_.at(leaf);
    while (pos < L->keys.size() && L->keys[pos] <= lo) ++pos;

    for (size_t i = pos; i < L->keys.size(); ++i) {
        out.emplace_back(L->keys[i], L->ptrs[i]);
    }

    // Walk right via leaf links
    RecPtr link = L->ptrs.back();
    while (is_link(link)) {
        PageId nxt = link_target(link);
        if (nxt == PID_NIL) break;

        const auto& R = leaves_.at(nxt);
        for (size_t i = 0; i < R.keys.size(); ++i) {
            if (R.keys[i] > lo) // enforce gt strictly
                out.emplace_back(R.keys[i], R.ptrs[i]);
        }

        link = R.ptrs.back();
    }
    // std::cerr << "Testing\n";
    return out;
}

bool BPlusTree::erase(float key, RecPtr ptr, uint32_t& hits) {
    hits = 0;
    if (root_ == PID_NIL) return false;

    // 1) Route to the first candidate leaf for 'key' (lower_bound convention: equals go right)
    std::vector<PageId> path;
    PageId cur = find_leaf_with_path(key, path, hits);
    if (cur == PID_NIL) return false;

    // Walk the equal-key run across linked leaves until we find (key,ptr) or exceed 'key'
    while (true) {
        if (kinds_.at(cur) != Kind::Leaf) return false; // structural corruption guard
        auto& L = leaves_.at(cur);

        // Invariant guard: ptrs.size() == keys.size() + 1 (last ptr is the leaf link)
        if (L.ptrs.size() < L.keys.size() + 1) {
            std::cerr << "[erase] Leaf " << cur << " has misaligned ptrs: keys="
                      << L.keys.size() << " ptrs=" << L.ptrs.size() << "\n";
            return false;
        }

        // 2) Search within this leaf: scan the equal-key run only
        size_t pos = lb_pos(L.keys, key);
        for (size_t i = pos; i < L.keys.size() && L.keys[i] == key; ++i) {
            if (i >= L.ptrs.size()) break; // defensive
            if (L.ptrs[i] != ptr) continue;

            // --- Found exact (key,ptr) in this leaf ---

            // Track old first key (to know if we must refresh separator)
            const bool had_any = !L.keys.empty();
            const float old_first = had_any ? L.keys.front() : 0.0f;

            // Remove the pair; keep the trailing link (so ptrs must remain +1 vs keys)
            L.keys.erase(L.keys.begin() + i);
            L.ptrs.erase(L.ptrs.begin() + i);
            if (L.ptrs.size() != L.keys.size() + 1) {
                std::cerr << "[erase] Leaf " << cur << " lost link alignment after erase.\n";
                return false;
            }

            // 3) If we just emptied a leaf that is also the root → tree becomes empty
            if (cur == root_ && L.keys.empty()) {
                root_ = PID_NIL;
                kinds_.clear();
                leaves_.clear();
                internals_.clear();
                next_id_ = 1; // assuming 0 is reserved
                return true;
            }

            // 4) If the leaf's first key changed, refresh the separator above it
            PageId parent = L.parent;
            if (parent != PID_NIL) {
                const auto& P = internals_.at(parent);
                auto it = std::find(P.children.begin(), P.children.end(), cur);
                if (it != P.children.end()) {
                    size_t child_idx = size_t(it - P.children.begin());
                    // If the separator sits between left child (child_idx-1) and this leaf,
                    // update it to the first key of the right child (i.e., this leaf).
                    if (!L.keys.empty() && child_idx > 0) {
                        refresh_parent_separator(parent, child_idx - 1);
                    } else if (L.keys.empty()) {
                        // If this leaf became empty, a subsequent merge may remove it,
                        // so we will rely on rebalancing/merge to fix separators.
                    }
                }
            }

            // 5) Rebalance if the (non-root) leaf underflows, then possibly fix ancestors
            const uint32_t minLoad = min_leaf_load();
            if (cur != root_ && L.keys.size() < minLoad) {
                // Identify parent and our index within it
                PageId parent = leaves_.at(cur).parent;
                if (parent == PID_NIL) {
                    // Shouldn't happen if cur != root_; but guard anyway
                    maybe_shrink_root();
                    return true;
                }
                auto& P = internals_.at(parent);
                auto it = std::find(P.children.begin(), P.children.end(), cur);
                if (it == P.children.end()) {
                    std::cerr << "[erase] Parent does not reference child leaf " << cur << "\n";
                    return true; // best effort: we've removed the data; tree is inconsistent
                }
                size_t child_idx = size_t(it - P.children.begin());

                if (!rebalance_leaf_by_borrow(cur, parent, child_idx)) {
                    // Merge; survivor is either left or right sibling
                    PageId survivor = merge_leaf_with_sibling(cur, parent, child_idx);

                    // After merge, parent may have lost one child → fix internal underflow upward
                    if (kinds_.at(parent) == Kind::Internal) {
                        auto& PP = internals_.at(parent);
                        if (PP.children.size() < min_internal_deg()) {
                            PageId gparent = PP.parent;
                            if (gparent != PID_NIL) {
                                auto& GP = internals_.at(gparent);
                                auto pit = std::find(GP.children.begin(), GP.children.end(), parent);
                                if (pit != GP.children.end()) {
                                    size_t pidx = size_t(pit - GP.children.begin());
                                    fix_internal_underflow(parent, gparent, pidx);
                                }
                            } else {
                                // parent was root; might collapse
                                maybe_shrink_root();
                            }
                        } else {
                            maybe_shrink_root();
                        }
                    } else {
                        maybe_shrink_root();
                    }

                    // Optional: if the survivor became the first child, separators above might need refresh.
                    // (Your merge/borrow helpers typically handle this via refresh_parent_separator.)
                    (void)survivor;
                } else {
                    // Borrow succeeded; parent separators were refreshed inside borrow path
                    maybe_shrink_root();
                }
            } else {
                // No underflow; separators already refreshed if needed
                maybe_shrink_root();
            }

            return true;
        }

        // 6) Not found here → advance to next leaf only if it can still contain 'key'
        RecPtr link = L.ptrs.back();            // trailing link
        if (!is_link(link)) break;
        PageId nxt = link_target(link);
        if (nxt == PID_NIL || nxt >= kinds_.size() || kinds_[nxt] != Kind::Leaf) break;

        const auto& R = leaves_.at(nxt);
        if (R.keys.empty()) break;
        if (R.keys.front() > key) break;        // next leaf starts past 'key' → stop

        cur = nxt;
    }

    // (key,ptr) not found among the equal-key run
    return false;
}

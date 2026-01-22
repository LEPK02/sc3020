#include <chrono>
#include <fstream>
#include <iostream>
#include <queue>
#include <iomanip>
#include <vector>
#include <stdexcept>
#include <unordered_map>

#include "cli.hpp"

namespace CLI {

void RunTask1_LoadAndReport(const std::string& games_path,
                            const std::string& disk_path) {
    std::ifstream fin(games_path);
    if (!fin.is_open()) {
        throw std::runtime_error("Failed to open input file: " + games_path);
    }

    DBDisk disk(disk_path);
    DBManager db(disk);

    std::string line;
    if (!std::getline(fin, line)) {
        throw std::runtime_error("Empty input file.");
    }

    uint64_t ingested = 0;
    uint64_t skipped = 0;
    std::vector<std::string> bad_lines;
    bad_lines.reserve(1024);

    while (std::getline(fin, line)) {
        line = trim(line);
        if (line.empty()) continue;
        auto toks = split_tokens(line);
        try {
            Record r = Record::from_tokens(toks);
            db.add_record(r);
            ++ingested;
        } catch (...) {
            ++skipped;
            if (bad_lines.size() < 10000) bad_lines.push_back(line);
        }
    }

    if (skipped > 0) {
        std::string log_path = disk_path + ".bad_rows.log";
        std::ofstream flog(log_path, std::ios::out | std::ios::binary);
        if (flog.is_open()) {
            flog << "# Total bad rows: " << skipped << "\n";
            flog << "# Showing up to the first " << bad_lines.size() << " bad lines:\n";
            for (const auto& s : bad_lines) flog << s << "\n";
        }
    }

    // --- Stats ---
    std::cout << std::fixed << std::setprecision(0);
    std::cout << "--- Storage Component Report ---\n";
    std::cout << "Block size (bytes):            " << BLOCK_SIZE_BYTES << "\n";
    std::cout << "Block header size (bytes):     " << BLOCK_HEADER_BYTES << "\n";
    std::cout << "Record size (bytes):           " << Record::SERIALIZED_SIZE << "\n";
    std::cout << "Records per data block:        " << db.get_records_per_block() << "\n";
    std::cout << "Total records ingested:        " << db.get_total_records() << "\n";
    std::cout << "Total blocks used (incl hdr):  " << db.get_total_blocks_used() << "\n";
    std::cout << "Data blocks (excl hdr):        " << (db.get_total_blocks_used() - 1) << "\n";

    std::cout << "\nFor Task 1:\n";
    std::cout << "- Size of a record:            " << Record::SERIALIZED_SIZE << " bytes\n";
    std::cout << "- Number of records:           " << ingested << "\n";
    std::cout << "- Records per block:           " << db.get_records_per_block() << "\n";
    std::cout << "- Number of blocks (data only):" << (db.get_total_blocks_used() - 1) << "\n";
}

void RunTask2_BuildIndexSequential(const std::string& disk_path,
                                   const std::string& index_path,
                                   bool verbose) {
    DBDisk data(disk_path);

    const uint32_t M = compute_internal_order(BLOCK_SIZE_BYTES);  // ~1024
    const uint32_t L = compute_leaf_capacity(BLOCK_SIZE_BYTES);   // ~682

    std::cout << "--- Index Build (sequential inserts) ---\n";
    std::cout << "Internal order (max children): " << M << "\n";
    std::cout << "Leaf capacity (entries):       " << L << "\n";

    BPlusTree tree(M, L);

    // index_all_ft_pct_sequential
    Block head; data.read_block(0, head);
    if (head.hdr[3] != 0) throw std::runtime_error("Block 0 not a header");
    const int32_t first_data_block = *reinterpret_cast<int32_t*>(head.payload.data() + 8);

    constexpr uint64_t PAGE=BLOCK_SIZE_BYTES, HDR=BLOCK_HEADER_BYTES, REC=Record::SERIALIZED_SIZE;

    for (int32_t bid = first_data_block; bid != -1; ){
        Block b; data.read_block((uint32_t)bid, b);
        if (b.hdr[0] != 0x44415441 /*'DATA'*/ || b.hdr[3] != 1)
            throw std::runtime_error("Expected DATA block");
        uint32_t rec_count = (uint32_t)b.hdr[4];

        const uint64_t base = (uint64_t)bid * PAGE + HDR;

        for (uint32_t i = 0; i < rec_count; ++i) {
            const size_t off_in_payload = (size_t)i * Record::SERIALIZED_SIZE;
            Record rec = Record::from_bytes(b.payload.data() + off_in_payload);
            if (rec.tombstone) continue;
            RecPtr ptr = make_recptr((uint32_t)bid, i);
            tree.insert(rec.ft_pct, ptr);
            // std::cout << "Insert key=" << rec.ft_pct << " ptr=" << ptr << "\n";
        }
        bid = b.hdr[5]; // next block id or -1
    }

    tree.report_tree(verbose);

    // tiny sanity probe
    PageId leaf; size_t pos;
    if (tree.find_ge(0.80f, leaf, pos)){
        const auto& Lf = tree.leaf(leaf);
        if (pos < Lf.keys.size()){
            std::cout << "First key >= 0.80: " << Lf.keys[pos]
                    << " at block=" << recptr_block(Lf.ptrs[pos])
                    << " slot="  << recptr_slot(Lf.ptrs[pos]) << "\n";
        } else {
            // next leaf via p(n+1)
            RecPtr tail = Lf.ptrs.back();
            if (is_link(tail) && link_target(tail)!=PID_NIL){
                const auto& L2 = tree.leaf(link_target(tail));
                if (!L2.keys.empty()){
                    std::cout << "First key in next leaf: " << L2.keys.front()
                            << " at block=" << recptr_block(L2.ptrs.front())
                            << " slot="  << recptr_slot(L2.ptrs.front()) << "\n";
                }
            }
        }
    }

    // --- Persist the tree ---
    tree.save(index_path);
}

void RunTask3_DeleteViaIndex(const std::string& disk_path,
                             const std::string& index_path,
                             float threshold) {
    using Clock = std::chrono::high_resolution_clock;

    auto start_time = Clock::now();

    BPlusTree tree(index_path);
    std::cout << "Loaded B+ tree from disk.\n";
    
    // DEBUG
    // tree.report_tree(false);

    // collect (key, ptr) from the index
    auto pairs = tree.pairs_gt(threshold);
    std::cout << "Total records to delete: " << pairs.size() << "\n";

    // group ptrs by block to tombstone in data file
    std::unordered_map<uint32_t, std::vector<uint32_t>> by_block;
    by_block.reserve(pairs.size());
    for (auto& kv : pairs) {
        RecPtr p = kv.second;
        by_block[recptr_block(p)].push_back(recptr_slot(p));
    }
    std::cout << "Total data blocks to access: " << by_block.size() << "\n";

    // tombstone data & erase from tree immediately
    DBDisk disk(disk_path);
    uint32_t deleted_count = 0;
    uint32_t total_index_hits = 0;
    uint32_t deleted_in_tree = 0;
    double sum_ft_pct_home = 0.0;

    for (const auto& [block_id, slots] : by_block) {
        Block b;
        disk.read_block(block_id, b);
        if (b.hdr[0] != 0x44415441 || b.hdr[3] != 1) throw std::runtime_error("Expected DATA block");
        uint32_t rec_count = static_cast<uint32_t>(b.hdr[4]);

        // dedupe slots to avoid double-decrement
        std::unordered_set<uint32_t> uniq(slots.begin(), slots.end());
        for (uint32_t s : uniq) {
            uint8_t* base = b.payload.data() + size_t(s) * Record::SERIALIZED_SIZE;
            uint8_t& tomb = base[Record::SERIALIZED_SIZE - 1]; // last byte
            if (tomb == 0) {
                tomb = 1; 
                --rec_count; 
                ++deleted_count;

                // accumulate FT_PCT_home for statistics
                Record rec = Record::from_bytes(base);
                sum_ft_pct_home += rec.ft_pct;

                // now erase corresponding entry from B+ tree
                for (auto it = pairs.begin(); it != pairs.end(); ++it) {
                    if (recptr_block(it->second) == block_id && recptr_slot(it->second) == s) {
                        uint32_t hits = 0;
                        if (tree.erase(it->first, it->second, hits)) {
                            ++deleted_in_tree;
                            total_index_hits += hits;
                        } else {
                            std::cerr << "Warning: index miss for ptr " << it->second 
                                      << " key " << it->first << "\n";
                        }
                        pairs.erase(it);
                        break;
                    }
                }
            }
        }
        b.hdr[4] = static_cast<int32_t>(rec_count); // update live count
        disk.write_block(block_id, b);
    }

    std::cout << "Total records deleted (data): " << deleted_count << "\n";

    // any remaining index entries that didn’t correspond to live data
    for (auto& [k, p] : pairs) {
        uint32_t hits = 0;
        if (tree.erase(k, p, hits)) {
            ++deleted_in_tree;
            total_index_hits += hits;
        } else {
            std::cerr << "Warning: index miss for ptr " << p << " key " << k << "\n";
        }
    }

    double pct = (pairs.empty() && deleted_count == 0)
        ? 0.0
        : (static_cast<double>(deleted_in_tree) / static_cast<double>(deleted_count + pairs.size())) * 100.0;

    std::cout << "Indexes successfully deleted: " << pct << "% | "
              << "index nodes accessed: " << total_index_hits << "\n";

    // --- Task 3.1 ---
    auto end_time = Clock::now();
    std::chrono::duration<double> elapsed = end_time - start_time;

    double avg_ft_pct_home = deleted_count > 0 ? (sum_ft_pct_home / deleted_count) : 0.0;

    uint32_t total_data_blocks = disk.total_blocks();
    auto bf_start = Clock::now();
    for (uint32_t b = 0; b < total_data_blocks; ++b) {
        Block blk;
        disk.read_block(b, blk);
    }
    auto bf_end = Clock::now();
    std::chrono::duration<double> bf_elapsed = bf_end - bf_start;

    std::cout << "\n--- Task 3.1 ---\n";
    std::cout << "Number of index nodes accessed: " << total_index_hits << "\n";
    std::cout << "Number of data blocks accessed by this process: " << by_block.size() << "\n";
    std::cout << "Number of games deleted: " << deleted_count << "\n";
    std::cout << "Average FT_PCT_home of deleted records: " << avg_ft_pct_home << "\n";
    std::cout << "Running time (indexed deletion): " << elapsed.count() << " seconds\n";
    std::cout << "Number of data blocks accessed by brute-force scan: " << total_data_blocks << "\n";
    std::cout << "Running time (brute-force scan): " << bf_elapsed.count() << " seconds\n";

    // --- Task 3.2 ---
    std::cout << "\n--- Task 3.2 ---\n";
    std::cout << "Number of nodes: " << tree.count_nodes() << "\n";
    std::cout << "Number of levels: " << tree.height() << "\n";

    auto root_keys = tree.root_keys();
    std::cout << "Root node keys: ";
    for (auto k : root_keys) std::cout << k << " ";
    std::cout << "\n";
}


} // namespace CLI

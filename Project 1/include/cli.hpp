// ========================== cli.hpp ==========================
#pragma once
#include <string>
#include "record.hpp"
#include "util.hpp"
#include <cstdint>
#include <unordered_set>

// Task 1
#include "db_manager.hpp"
#include "db_disk.hpp"

// Task 2 & 3
#include "bptree.hpp"
#include "index_page_codec.hpp"

namespace CLI {

// Runs Task 1 end-to-end: load + stats
void RunTask1_LoadAndReport(const std::string& games_path,
                            const std::string& disk_path);

void RunTask2_BuildIndexSequential(const std::string& disk_path,
                                   const std::string& index_path,
                                   bool verbose=false);

// Runs Task 3: delete FT_PCT_home > threshold via B+ tree, print & return results
void RunTask3_DeleteViaIndex(const std::string& disk_path,
                                    const std::string& index_path,
                                    float threshold);

// // Prints comparison vs linear scan
// void PrintComparison(const BPlusTree::DeleteResult& idx_res,
//                      const ScanBaseline& base_res);

} // namespace CLI
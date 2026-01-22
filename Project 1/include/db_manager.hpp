#pragma once
#include "db_disk.hpp"
#include "record.hpp"
#include <cstdint>

class DBManager {
    DBDisk& disk;
    uint32_t next_free_block_id = 0;
    int32_t  first_data_block   = -1;
    int32_t  last_data_block    = -1;
    uint64_t total_records      = 0;

    Block cur;
    uint32_t cur_block_id = 0;
    uint32_t cur_rec_in_block = 0;

    static int32_t MAGIC_HEAD();
    static int32_t MAGIC_DATA();
    static uint32_t recs_per_block();

    void write_header_block();
    void start_new_data_block();
    void flush_current_block();

public:
    explicit DBManager(DBDisk& d);
    ~DBManager();

    void add_record(const Record& r);

    uint64_t get_total_records() const;
    uint32_t get_records_per_block() const;
    uint32_t get_total_blocks_used() const;
};

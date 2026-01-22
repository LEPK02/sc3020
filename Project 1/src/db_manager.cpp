#include "db_manager.hpp"
#include <cstring>
#include <stdexcept>

// --- Static helpers ---
int32_t DBManager::MAGIC_HEAD(){ return 0x48454144; } // 'HEAD'
int32_t DBManager::MAGIC_DATA(){ return 0x44415441; } // 'DATA'

uint32_t DBManager::recs_per_block() {
    return (BLOCK_SIZE_BYTES - BLOCK_HEADER_BYTES) / Record::SERIALIZED_SIZE;
}

// --- Private methods ---
void DBManager::write_header_block() {
    Block b;
    b.hdr[0] = MAGIC_HEAD();
    b.hdr[1] = 1;               // version
    b.hdr[2] = 0;               // block_id
    b.hdr[3] = 0;               // type=header

    uint8_t *p = b.payload.data();
    memcpy(p+0, &total_records, 8);
    memcpy(p+8, &first_data_block, 4);
    memcpy(p+12,&last_data_block, 4);

    disk.write_block(0, b);
}

void DBManager::start_new_data_block() {
    cur = Block();
    cur_block_id = next_free_block_id++;
    cur.hdr[0] = MAGIC_DATA();
    cur.hdr[1] = 1;
    cur.hdr[2] = (int32_t)cur_block_id;
    cur.hdr[3] = 1; // type=data
    cur.hdr[4] = 0; // rec_count
    cur.hdr[5] = -1; // next
    cur.hdr[6] = last_data_block; // prev

    if(last_data_block>=0){
        Block prev;
        disk.read_block((uint32_t)last_data_block, prev);
        prev.hdr[5] = (int32_t)cur_block_id;
        disk.write_block((uint32_t)last_data_block, prev);
    }
    if(first_data_block<0) first_data_block = (int32_t)cur_block_id;
    last_data_block = (int32_t)cur_block_id;
    cur_rec_in_block = 0;
}

void DBManager::flush_current_block() {
    if(cur.hdr[0] != MAGIC_DATA()) return;
    disk.write_block(cur_block_id, cur);
}

// --- Public methods ---
DBManager::DBManager(DBDisk& d): disk(d){
    next_free_block_id = 1; // reserve block 0 for header
    write_header_block();
    start_new_data_block();
}

DBManager::~DBManager(){
    try{
        flush_current_block();
        write_header_block();
    }catch(...){}
}

void DBManager::add_record(const Record& r){
    if(cur_rec_in_block >= recs_per_block()){
        flush_current_block();
        start_new_data_block();
    }
    auto bytes = r.to_bytes();
    size_t offset = (size_t)cur_rec_in_block * Record::SERIALIZED_SIZE;
    memcpy(cur.payload.data()+offset, bytes.data(), bytes.size());
    cur_rec_in_block++;
    cur.hdr[4] = (int32_t)cur_rec_in_block;
    total_records++;
}

uint64_t DBManager::get_total_records() const { return total_records; }
uint32_t DBManager::get_records_per_block() const { return recs_per_block(); }
uint32_t DBManager::get_total_blocks_used() const { return next_free_block_id; }

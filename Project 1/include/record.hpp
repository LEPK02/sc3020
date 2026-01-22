#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

/*
0–9     : date[10]
10–13   : team_id (int32)
14–17   : pts (int32)
18–21   : fg_pct (float)
22–25   : ft_pct (float)
26–29   : fg3_pct (float)
30–33   : ast (int32)
34–37   : reb (int32)
38      : win (uint8)
39      : tombstone
*/

struct Record {
    std::string date;      // 10 ASCII bytes padded with ' '
    int32_t team_id{};     // 4 bytes
    int32_t pts{};         // 4 bytes
    float fg_pct{};        // 4 bytes
    float ft_pct{};        // 4 bytes
    float fg3_pct{};       // 4 bytes
    int32_t ast{};         // 4 bytes
    int32_t reb{};         // 4 bytes
    uint8_t win{};         // 1 byte (0 or 1)
    uint8_t tombstone{};   // 1 byte (0 or 1)

    static constexpr size_t SERIALIZED_SIZE = 40; 

    // Create Record from tokenized CSV line
    static Record from_tokens(const std::vector<std::string>& t);

    // Serialize to 40 bytes
    std::array<uint8_t, SERIALIZED_SIZE> to_bytes() const;

    // Deserialize from 40 bytes
    static Record from_bytes(const uint8_t* buf);
};

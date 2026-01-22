#include "record.hpp"
#include <cstring>
#include <stdexcept>

Record Record::from_tokens(const std::vector<std::string>& t) {
    if (t.size() < 9) throw std::runtime_error("Bad row: expected 9 columns");
    Record r;
    r.date   = t[0];
    r.team_id= std::stoi(t[1]);
    r.pts    = std::stoi(t[2]);
    r.fg_pct = std::stof(t[3]);
    r.ft_pct = std::stof(t[4]);
    r.fg3_pct= std::stof(t[5]);
    r.ast    = std::stoi(t[6]);
    r.reb    = std::stoi(t[7]);
    r.win    = static_cast<uint8_t>(std::stoi(t[8]));
    return r;
}

std::array<uint8_t, Record::SERIALIZED_SIZE> Record::to_bytes() const {
    std::array<uint8_t, SERIALIZED_SIZE> buf{};
    std::string d = date;
    if (d.size() > 10) d = d.substr(0, 10);
    if (d.size() < 10) d += std::string(10 - d.size(), ' ');
    std::memcpy(buf.data(), d.data(), 10);

    size_t off = 10;
    auto wr_i32 = [&](int32_t v){ std::memcpy(buf.data()+off, &v, 4); off+=4; };
    auto wr_f32 = [&](float   v){ std::memcpy(buf.data()+off, &v, 4); off+=4; };

    wr_i32(team_id);
    wr_i32(pts);
    wr_f32(fg_pct);
    wr_f32(ft_pct);
    wr_f32(fg3_pct);
    wr_i32(ast);
    wr_i32(reb);

    buf[off++] = win;
    buf[off++] = tombstone;
    return buf;
}

Record Record::from_bytes(const uint8_t* buf) {
    Record r;
    // Date is fixed-width 10 chars
    r.date = std::string(reinterpret_cast<const char*>(buf), 10);
    // trim trailing spaces
    while (!r.date.empty() && r.date.back() == ' ') r.date.pop_back();

    size_t off = 10;
    auto rd_i32 = [&](int32_t& v){ std::memcpy(&v, buf+off, 4); off+=4; };
    auto rd_f32 = [&](float& v){   std::memcpy(&v, buf+off, 4); off+=4; };

    rd_i32(r.team_id);
    rd_i32(r.pts);
    rd_f32(r.fg_pct);
    rd_f32(r.ft_pct);
    rd_f32(r.fg3_pct);
    rd_i32(r.ast);
    rd_i32(r.reb);

    r.win = buf[off++];
    r.tombstone = buf[off++];
    return r;
}
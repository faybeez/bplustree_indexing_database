#ifndef RECORD_HPP
#define RECORD_HPP

#include "config.hpp"
#include <cstring>
#include <string>
#include <sstream>
#include <iomanip>
#include <iostream>

#pragma pack(push, 1)
// Fixed-length 36-byte NBA game record aligned to 4-byte boundaries
struct Record {
    char     game_date_est[10]; // "DD/MM/YYYY" (10 bytes)
    uint8_t  home_team_wins;    // 1 byte (0 or 1)
    uint8_t  pad1;              // 1 byte padding (aligns next uint32_t to 12 bytes)
    uint32_t team_id_home;      // 4 bytes
    float    fg_pct_home;       // 4 bytes (Key for B+ tree)
    float    ft_pct_home;       // 4 bytes
    float    fg3_pct_home;      // 4 bytes
    int16_t  pts_home;          // 2 bytes (-1 if null)
    int16_t  ast_home;          // 2 bytes (-1 if null)
    int16_t  reb_home;          // 2 bytes (-1 if null)
    uint16_t pad2;              // 2 bytes padding to round struct up to 36 bytes

    Record() {
        std::memset(this, 0, sizeof(Record));
        pts_home = NULL_INT16;
        ast_home = NULL_INT16;
        reb_home = NULL_INT16;
        fg_pct_home = NULL_FLOAT;
        ft_pct_home = NULL_FLOAT;
        fg3_pct_home = NULL_FLOAT;
    }

    // Parse a TSV row from games.txt
    static Record from_tsv(const std::string& line) {
        Record rec;
        std::stringstream ss(line);
        std::string token;
        int col = 0;

        while (std::getline(ss, token, '\t')) {
            // Trim carriage return or spaces
            while (!token.empty() && (token.back() == '\r' || token.back() == ' ')) {
                token.pop_back();
            }

            switch (col) {
                case 0: // GAME_DATE_EST
                    std::strncpy(rec.game_date_est, token.c_str(), 10);
                    break;
                case 1: // TEAM_ID_home
                    if (!token.empty()) rec.team_id_home = static_cast<uint32_t>(std::stoul(token));
                    break;
                case 2: // PTS_home
                    rec.pts_home = token.empty() ? NULL_INT16 : static_cast<int16_t>(std::stoi(token));
                    break;
                case 3: // FG_PCT_home
                    rec.fg_pct_home = token.empty() ? NULL_FLOAT : std::stof(token);
                    break;
                case 4: // FT_PCT_home
                    rec.ft_pct_home = token.empty() ? NULL_FLOAT : std::stof(token);
                    break;
                case 5: // FG3_PCT_home
                    rec.fg3_pct_home = token.empty() ? NULL_FLOAT : std::stof(token);
                    break;
                case 6: // AST_home
                    rec.ast_home = token.empty() ? NULL_INT16 : static_cast<int16_t>(std::stoi(token));
                    break;
                case 7: // REB_home
                    rec.reb_home = token.empty() ? NULL_INT16 : static_cast<int16_t>(std::stoi(token));
                    break;
                case 8: // HOME_TEAM_WINS
                    if (!token.empty()) rec.home_team_wins = static_cast<uint8_t>(std::stoi(token));
                    break;
            }
            col++;
        }
        return rec;
    }

    void print() const {
        std::string date(game_date_est, 10);
        std::cout << "Date: " << date
                  << " | Team: " << team_id_home
                  << " | PTS: " << pts_home
                  << " | FG_PCT: " << std::fixed << std::setprecision(3) << fg_pct_home
                  << " | FT_PCT: " << ft_pct_home
                  << " | 3PT_PCT: " << fg3_pct_home
                  << " | AST: " << ast_home
                  << " | REB: " << reb_home
                  << " | WIN: " << static_cast<int>(home_team_wins)
                  << "\n";
    }
};
#pragma pack(pop)

static_assert(sizeof(Record) == 36, "Error: Record struct must be exactly 36 bytes");

#endif // RECORD_HPP

#ifndef RECORD_HPP
#define RECORD_HPP

#include "config.hpp"
#include <cstring>
#include <string>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <ctime>

#pragma pack(push, 1)

// helper functions to convert between unix epoch and dd/mm/yyyy format
std::string unixToDDMMYYYY(std::int32_t unix_time)
{
    // Convert int32_t to time_t
    std::time_t t = static_cast<std::time_t>(unix_time);

    // Get local time structure (use std::gmtime for UTC)
    std::tm *tm_ptr = std::localtime(&t);

    if (tm_ptr == nullptr)
    {
        return "Invalid time";
    }

    // Format the date as dd/mm/yyyy
    char buffer[11];
    std::strftime(buffer, sizeof(buffer), "%d/%m/%Y", tm_ptr);

    return std::string(buffer);
}

std::uint32_t DDMMYYYYToUnix(const std::string &date_str)
{
    std::tm t = {};
    std::istringstream ss(date_str);

    // Parse the string using the DD/MM/YYYY format
    ss >> std::get_time(&t, "%d/%m/%Y");

    if (ss.fail())
    {
        throw std::runtime_error("Failed to parse date string: " + date_str);
    }

    // set time to midnight
    t.tm_hour = 0;
    t.tm_min = 0;
    t.tm_sec = 0;
    t.tm_isdst = -1; // Not considering daylight saving time

    // Convert std::tm to Unix epoch time (seconds since Jan 1, 1970)
    // Note: mktime interprets the time in the system's local time zone.
    std::time_t epoch_time = std::mktime(&t);

    return static_cast<std::uint32_t>(epoch_time);
}
struct Record
{
    uint32_t game_date_est; // date month year in unix epoch format (4 bytes)
    uint32_t team_id_home;  // 4 bytes
    float fg_pct_home;      // 4 bytes (Key for B+ tree)
    float ft_pct_home;      // 4 bytes
    float fg3_pct_home;     // 4 bytes
    int16_t pts_home;       // 2 bytes (-1 if null)
    int16_t ast_home;       // 2 bytes (-1 if null)
    int16_t reb_home;       // 2 bytes (-1 if null)
    bool home_team_wins;    // 1 byte (t/f)
    uint8_t pad1;           // 1 byte padding to round struct up to 28 bytes

    Record()
    {
        std::memset(this, 0, sizeof(Record));
        pts_home = NULL_INT16;
        ast_home = NULL_INT16;
        reb_home = NULL_INT16;
        fg_pct_home = NULL_FLOAT;
        ft_pct_home = NULL_FLOAT;
        fg3_pct_home = NULL_FLOAT;
    }

    // Parse a TSV row from games.txt
    static Record from_tsv(const std::string &line)
    {
        Record rec;
        std::stringstream ss(line);
        std::string token;
        int col = 0;

        while (std::getline(ss, token, '\t'))
        {
            // Trim carriage return or spaces
            while (!token.empty() && (token.back() == '\r' || token.back() == ' '))
            {
                token.pop_back();
            }

            switch (col)
            {
            case 0: // GAME_DATE_EST
                rec.game_date_est = DDMMYYYYToUnix(token);
                break;
            case 1: // TEAM_ID_home
                if (!token.empty())
                    rec.team_id_home = static_cast<uint32_t>(std::stoul(token));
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
                if (!token.empty())
                    rec.home_team_wins = static_cast<bool>(std::stoi(token));
                break;
            }
            col++;
        }
        return rec;
    }

    void print() const
    {
        std::cout << "Date: " << unixToDDMMYYYY(game_date_est)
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

static_assert(sizeof(Record) == 28, "Error: Record struct must be exactly 28 bytes");

#endif // RECORD_HPP

#pragma once

#include "LibretroCore.h"
#include <string>
#include <vector>
#include <cstdint>

class SessionBackup {
public:
    SessionBackup(const std::string& save_dir = "saves");
    ~SessionBackup() = default;

    bool backup_session(const std::vector<uint8_t>& sram, LibretroCore& core, const std::string& filename);
    bool load_session(LibretroCore& core);
    size_t calculate_contribution(const std::vector<uint8_t>& current_sram) const;
    std::string generate_timestamp_filename(const std::string& username = "") const;

private:
    std::string save_dir;
    std::string primary_save_path;
    std::string primary_state_path;

    bool create_save_directory();
    std::string sanitize_filename(const std::string& input) const;
    bool write_session_zip(const std::string& path, const std::vector<uint8_t>& sram, const std::vector<uint8_t>& savestate);
};
#include "SessionBackup.h"
#include <cstdio>
#include <ctime>
#include <sys/stat.h>
#include <algorithm>
#include <miniz/miniz.h>
#include <miniz/miniz_zip.h>

#ifndef MZ_DEFAULT_LEVEL
#define MZ_DEFAULT_LEVEL 6
#endif

SessionBackup::SessionBackup(const std::string& save_dir)
    : save_dir(save_dir)
    , primary_save_path(save_dir + "/current.sav")
    , primary_state_path(save_dir + "/current.state")
{
    create_save_directory();
}

bool SessionBackup::create_save_directory() {
    struct stat st = {};
    if (stat(save_dir.c_str(), &st) == -1) {
        return mkdir(save_dir.c_str(), 0755) == 0;
    }
    return S_ISDIR(st.st_mode);
}

std::string SessionBackup::sanitize_filename(const std::string& input) const {
    std::string result = input;
    const char invalid_chars[] = "/\\:*?\"<>|";
    for (char c : invalid_chars) {
        std::replace(result.begin(), result.end(), c, '_');
    }
    return result;
}

std::string SessionBackup::generate_timestamp_filename(const std::string& username) const {
    time_t now = time(nullptr);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", localtime(&now));
    
    std::string filename = save_dir + "/" + std::string(buf);
    if (!username.empty()) {
        filename += "_" + sanitize_filename(username);
    }
    filename += ".zip";
    
    return filename;
}

bool SessionBackup::write_session_zip(const std::string& path, const std::vector<uint8_t>& sram, const std::vector<uint8_t>& savestate) {
    mz_zip_archive zip_archive;
    memset(&zip_archive, 0, sizeof(zip_archive));

    if (!mz_zip_writer_init_file(&zip_archive, path.c_str(), 0)) {
        fprintf(stderr, "Failed to create zip archive\n");
        return false;
    }

    // Write SRAM file
    if (!mz_zip_writer_add_mem(&zip_archive, "session.sav", sram.data(), sram.size(), MZ_DEFAULT_LEVEL)) {
        fprintf(stderr, "Failed to add sram to archive\n");
        mz_zip_writer_end(&zip_archive);
        return false;
    }

    // Write savestate file
    if (!mz_zip_writer_add_mem(&zip_archive, "session.state", savestate.data(), savestate.size(), MZ_DEFAULT_LEVEL)) {
        fprintf(stderr, "Failed to add savestate to archive\n");
        mz_zip_writer_end(&zip_archive);
        return false;
    }

    if (!mz_zip_writer_finalize_archive(&zip_archive)) {
        fprintf(stderr, "Failed to finalize archive\n");
        mz_zip_writer_end(&zip_archive);
        return false;
    }

    mz_zip_writer_end(&zip_archive);
    return true;
}

size_t SessionBackup::calculate_contribution(const std::vector<uint8_t>& current_sram) const {
    FILE* f = fopen(primary_save_path.c_str(), "rb");
    if (!f) {
        // No previous save, all bytes are new
        return current_sram.size();
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size != static_cast<long>(current_sram.size())) {
        fclose(f);
        return current_sram.size();
    }

    std::vector<uint8_t> old_sram(size);
    if (fread(old_sram.data(), 1, size, f) != static_cast<size_t>(size)) {
        fclose(f);
        return current_sram.size();
    }
    fclose(f);

    size_t diff = 0;
    for (size_t i = 0; i < current_sram.size(); i++) {
        if (current_sram[i] != old_sram[i]) {
            diff++;
        }
    }

    return diff;
}

bool SessionBackup::backup_session(const std::vector<uint8_t>& sram, LibretroCore& core, const std::string& filename) {
    if (sram.empty()) {
        fprintf(stderr, "No SRAM data provided\n");
        return false;
    }

    // Get savestate from core
    size_t state_size = core.serialize_size();
    if (state_size == 0) {
        fprintf(stderr, "Failed to get savestate size\n");
        return false;
    }

    std::vector<uint8_t> state_data(state_size);
    if (!core.serialize(state_data.data(), state_size)) {
        fprintf(stderr, "Failed to serialize savestate\n");
        return false;
    }

    // Write tar.gz archive
    if (!write_session_zip(filename, sram, state_data)) {
        fprintf(stderr, "Failed to write backup archive\n");
        return false;
    }

    // Update primary save file
    FILE* f = fopen(primary_save_path.c_str(), "wb");
    if (f) {
        fwrite(sram.data(), 1, sram.size(), f);
        fclose(f);
    }

    // Update primary state file
    f = fopen(primary_state_path.c_str(), "wb");
    if (f) {
        fwrite(state_data.data(), 1, state_data.size(), f);
        fclose(f);
    }

    printf("Backup saved to: %s\n", filename.c_str());
    return true;
}

bool SessionBackup::load_session(LibretroCore& core) {
    // First try to load full savestate
    FILE* f = fopen(primary_state_path.c_str(), "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long state_size = ftell(f);
        fseek(f, 0, SEEK_SET);

        size_t expected_size = core.serialize_size();
        if (state_size == static_cast<long>(expected_size)) {
            std::vector<uint8_t> state_data(state_size);
            if (fread(state_data.data(), 1, state_size, f) == static_cast<size_t>(state_size)) {
                if (core.unserialize(state_data.data(), state_size)) {
                    fclose(f);
                    printf("Loaded full savestate: %s\n", primary_state_path.c_str());
                    return true;
                }
            }
        }
        fclose(f);
        printf("Savestate invalid or outdated, falling back to SRAM\n");
    }

    // Fallback to SRAM only
    f = fopen(primary_save_path.c_str(), "rb");
    if (!f) {
        printf("No primary save file found, using fresh save\n");
        return true;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    size_t sram_size = core.get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (size != static_cast<long>(sram_size)) {
        fprintf(stderr, "Save file size mismatch, expected %zu, got %ld\n", sram_size, size);
        fclose(f);
        return false;
    }

    void* sram_data = core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (!sram_data) {
        fprintf(stderr, "No SRAM memory available\n");
        fclose(f);
        return false;
    }

    auto read_bytes = fread(sram_data, 1, sram_size, f);
    (void)read_bytes;
    fclose(f);

    printf("Loaded primary SRAM save: %s\n", primary_save_path.c_str());
    return true;
}
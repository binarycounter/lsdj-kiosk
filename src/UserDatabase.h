#pragma once

#include <string>
#include <vector>
#include <map>
#include <ctime>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

class UserDatabase {
public:
    struct Session {
        std::string username;
        std::time_t start_time;
        std::time_t end_time;
        std::string backup_path;
        size_t contribution_bytes;
    };

    UserDatabase(const std::string& db_path = "users.json");

    // User management
    std::vector<std::string> get_users_sorted_by_recent() const;
    bool        add_user(const std::string& username);
    bool        user_exists(const std::string& username) const;
    void        update_user_login(const std::string& username);
    std::time_t get_user_last_login(const std::string& username) const;

    // Session logging
    void log_session(const Session& session);
    std::vector<Session> get_user_sessions(const std::string& username) const;

    // Persistence
    bool save() const;
    bool load();

private:
    std::string db_path;
    std::map<std::string, std::time_t> users;  // username -> last login timestamp
    std::vector<Session> session_log;
};

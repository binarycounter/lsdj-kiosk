#include "UserDatabase.h"
#include <fstream>
#include <algorithm>
#include <cstdio>
#include <unistd.h>

UserDatabase::UserDatabase(const std::string& db_path)
    : db_path(db_path)
{
    load();
}

bool UserDatabase::load() {
    std::ifstream file(db_path);
    if (!file.is_open()) return true;

    try {
        json j;
        file >> j;

        if (j.contains("users")) {
            users.clear();
            for (auto& [key, value] : j["users"].items()) {
                users[key] = value.get<std::time_t>();
            }
        }

        if (j.contains("sessions")) {
            session_log.clear();
            for (const auto& item : j["sessions"]) {
                Session s;
                s.username           = item["username"].get<std::string>();
                s.start_time         = item["start_time"].get<std::time_t>();
                s.end_time           = item["end_time"].get<std::time_t>();
                s.backup_path        = item["backup_path"].get<std::string>();
                s.contribution_bytes = item["contribution_bytes"].get<size_t>();
                session_log.push_back(s);
            }
        }
        return true;
    } catch (const json::exception& e) {
        fprintf(stderr, "Failed to parse user database: %s\n", e.what());
        return false;
    }
}

bool UserDatabase::save() const {
    json j;

    j["users"] = json::object();
    for (const auto& [username, timestamp] : users) {
        j["users"][username] = timestamp;
    }

    j["sessions"] = json::array();
    for (const auto& session : session_log) {
        json s;
        s["username"]           = session.username;
        s["start_time"]         = session.start_time;
        s["end_time"]           = session.end_time;
        s["backup_path"]        = session.backup_path;
        s["contribution_bytes"] = session.contribution_bytes;
        j["sessions"].push_back(s);
    }

    std::string json_str = j.dump(4);
    std::string temp_path = db_path + ".tmp";
    FILE* file = fopen(temp_path.c_str(), "w");
    if (!file) {
        fprintf(stderr, "Failed to open temp file for writing database\n");
        return false;
    }

    fwrite(json_str.data(), 1, json_str.size(), file);
    fflush(file);
    fsync(fileno(file));
    fclose(file);

    if (std::rename(temp_path.c_str(), db_path.c_str()) != 0) {
        fprintf(stderr, "Failed to rename temp database file\n");
        std::remove(temp_path.c_str());
        return false;
    }
    return true;
}

std::vector<std::string> UserDatabase::get_users_sorted_by_recent() const {
    std::vector<std::pair<std::string, std::time_t>> user_list(users.begin(), users.end());

    std::sort(user_list.begin(), user_list.end(),
        [](const auto& a, const auto& b) { return a.second > b.second; });

    std::vector<std::string> result;
    for (const auto& pair : user_list) result.push_back(pair.first);
    return result;
}

bool UserDatabase::add_user(const std::string& username) {
    if (user_exists(username)) return false;
    users[username] = std::time(nullptr);
    return save();
}

bool UserDatabase::user_exists(const std::string& username) const {
    return users.find(username) != users.end();
}

void UserDatabase::update_user_login(const std::string& username) {
    users[username] = std::time(nullptr);
    save();
}

std::time_t UserDatabase::get_user_last_login(const std::string& username) const {
    auto it = users.find(username);
    return (it != users.end()) ? it->second : 0;
}

void UserDatabase::log_session(const Session& session) {
    session_log.push_back(session);
    save();
}

std::vector<UserDatabase::Session> UserDatabase::get_user_sessions(const std::string& username) const {
    std::vector<Session> result;
    for (const auto& session : session_log) {
        if (session.username == username) result.push_back(session);
    }
    return result;
}

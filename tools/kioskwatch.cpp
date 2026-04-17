#include <SDL2/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <signal.h>
#include <ctime>
#include <vector>

static const char* SOCKET_PATH = "/tmp/lsdj-kiosk-heartbeat.sock";
static const int  HEARTBEAT_TIMEOUT = 30;
static const int  CHECK_INTERVAL_MS = 2000;

static pid_t                g_child_pid = 0;
static volatile sig_atomic_t g_running  = 1;
static std::vector<SDL_GameController*> g_controllers;

static void handle_signal(int) { g_running = 0; }

static int create_server_socket(const char* path) {
    unlink(path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("kioskwatch: socket"); return -1; }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("kioskwatch: bind"); close(fd); return -1;
    }
    if (listen(fd, 1) < 0) {
        perror("kioskwatch: listen"); close(fd); return -1;
    }
    return fd;
}

static pid_t launch_app(const char* path, char* const* child_argv) {
    pid_t pid = fork();
    if (pid < 0) { perror("kioskwatch: fork"); return -1; }
    if (pid == 0) {
        execv(path, child_argv);
        fprintf(stderr, "kioskwatch: exec %s failed: %s\n", path, strerror(errno));
        _exit(1);
    }
    return pid;
}

static bool child_alive(pid_t pid) {
    return waitpid(pid, nullptr, WNOHANG) == 0;
}

static void kill_child(pid_t pid) {
    if (pid > 0) {
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
    }
}

int main(int argc, char* argv[]) {
    signal(SIGINT,  handle_signal);
    signal(SIGTERM, handle_signal);
    signal(SIGPIPE, SIG_IGN);

    const char* app_path = "./lsdj-kiosk";
    int child_arg_offset = 1;
    if (argc > 1) {
        app_path = argv[1];
        child_arg_offset = 2;
    }

    std::vector<const char*> child_argv;
    child_argv.push_back(app_path);
    for (int i = child_arg_offset; i < argc; i++)
        child_argv.push_back(argv[i]);
    child_argv.push_back(nullptr);

    if (SDL_Init(SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) < 0) {
        fprintf(stderr, "kioskwatch: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    int sock_fd = create_server_socket(SOCKET_PATH);
    if (sock_fd < 0) { SDL_Quit(); return 1; }

    fprintf(stderr, "kioskwatch: launching %s\n", app_path);
    g_child_pid = launch_app(app_path, (char* const*)child_argv.data());
    if (g_child_pid < 0) {
        close(sock_fd); unlink(SOCKET_PATH); SDL_Quit();
        return 1;
    }

    time_t last_heartbeat = time(nullptr);
    int    client_fd      = -1;

    while (g_running) {
        // 1. Check child process
        if (g_child_pid > 0 && !child_alive(g_child_pid)) {
            fprintf(stderr, "kioskwatch: app died, restarting...\n");
            waitpid(g_child_pid, nullptr, 0);
            g_child_pid = launch_app(app_path, (char* const*)child_argv.data());
            last_heartbeat = time(nullptr);
        }

        // 2. Accept heartbeat + read from client (non-blocking via select)
        if (sock_fd >= 0) {
            fd_set rfds;
            FD_ZERO(&rfds); FD_SET(sock_fd, &rfds);
            struct timeval tv = {0, 0};
            if (select(sock_fd + 1, &rfds, nullptr, nullptr, &tv) > 0) {
                if (client_fd >= 0) { close(client_fd); client_fd = -1; }
                client_fd = accept(sock_fd, nullptr, nullptr);
            }
            if (client_fd >= 0) {
                FD_ZERO(&rfds); FD_SET(client_fd, &rfds);
                tv.tv_sec = 0; tv.tv_usec = 0;
                if (select(client_fd + 1, &rfds, nullptr, nullptr, &tv) > 0) {
                    char buf[64];
                    ssize_t n = read(client_fd, buf, sizeof(buf));
                    if (n > 0) last_heartbeat = time(nullptr);
                    else { close(client_fd); client_fd = -1; }
                }
            }
        }

        // 3. Heartbeat timeout
        if (g_child_pid > 0 && (time(nullptr) - last_heartbeat) > HEARTBEAT_TIMEOUT) {
            fprintf(stderr, "kioskwatch: heartbeat timeout, killing/restarting\n");
            kill_child(g_child_pid);
            g_child_pid = launch_app(app_path, (char* const*)child_argv.data());
            last_heartbeat = time(nullptr);
        }

        // 4. SDL events + controller combo detection
        SDL_GameControllerUpdate();
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                SDL_GameController* c = SDL_GameControllerOpen(ev.cdevice.which);
                if (c) g_controllers.push_back(c);
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (auto it = g_controllers.begin(); it != g_controllers.end(); ++it) {
                    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(*it)) == ev.cdevice.which) {
                        SDL_GameControllerClose(*it);
                        g_controllers.erase(it);
                        break;
                    }
                }
            }
        }

        bool restart = false, quit = false;
        for (auto ctrl : g_controllers) {
            bool l2 = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_TRIGGERLEFT)  > 2000
                   || SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
            bool r2 = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 2000
                   || SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
            bool north = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_X);
            bool l3    = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_LEFTSTICK);
            bool r3    = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_RIGHTSTICK);

            if (l2 && r2 && north && l3) restart = true;
            if (l2 && r2 && north && r3) quit    = true;
        }

        if (restart) {
            fprintf(stderr, "kioskwatch: L2+R2+X+L3 combo, restarting\n");
            kill_child(g_child_pid);
            g_child_pid = launch_app(app_path, (char* const*)child_argv.data());
            last_heartbeat = time(nullptr);
        }
        if (quit) {
            fprintf(stderr, "kioskwatch: L2+R2+X+R3 combo, killing app and exiting\n");
            kill_child(g_child_pid);
            break;
        }

        SDL_Delay(CHECK_INTERVAL_MS);
    }

    kill_child(g_child_pid);
    for (auto c : g_controllers) SDL_GameControllerClose(c);
    if (client_fd >= 0) close(client_fd);
    if (sock_fd >= 0) { close(sock_fd); unlink(SOCKET_PATH); }
    SDL_Quit();
    return 0;
}

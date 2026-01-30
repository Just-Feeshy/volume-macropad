// macropad_volume.c
// Build:
//   cc -O2 -Wall macropad_volume.c -o macropad_volume $(pkg-config --cflags --libs libgpiod)
//
// Run (usually needs root unless you set udev permissions):
//   sudo ./macropad_volume --chip /dev/gpiochip4
//
// Buttons assumed wired: GPIO -> switch -> GND (pull-up enabled)
// Falling edge = pressed

#include <errno.h>
#include <getopt.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <sys/types.h>

#include <gpiod.h>

static volatile sig_atomic_t g_running = 1;
static void on_sig(int s) { (void)s; g_running = 0; }

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static const char* pick_target_user(void) {
    const char* u = getenv("TARGET_USER");
    if (u && *u) return u;

    u = getenv("SUDO_USER");
    if (u && *u) return u;

    if (getuid() != 0) {
        struct passwd* pw = getpwuid(getuid());
        return (pw && pw->pw_name) ? pw->pw_name : NULL;
    }

    return NULL;
}

static void exec_as_user(const char* user, const char* path, const char* flag) {
    struct passwd* pw = getpwnam(user);
    if (!pw) {
        fprintf(stderr, "Unknown user '%s'\n", user);
        _exit(127);
    }

    if (initgroups(pw->pw_name, pw->pw_gid) != 0) {
        fprintf(stderr, "initgroups failed: %s\n", strerror(errno));
        _exit(127);
    }

    if (setgid(pw->pw_gid) != 0 || setuid(pw->pw_uid) != 0) {
        fprintf(stderr, "setgid/setuid failed: %s\n", strerror(errno));
        _exit(127);
    }

    char xdg[64], dbus[128];
    snprintf(xdg, sizeof(xdg), "/run/user/%d", (int)pw->pw_uid);
    snprintf(dbus, sizeof(dbus), "unix:path=/run/user/%d/bus", (int)pw->pw_uid);

    setenv("HOME", pw->pw_dir, 1);
    setenv("USER", pw->pw_name, 1);
    setenv("LOGNAME", pw->pw_name, 1);
    setenv("XDG_RUNTIME_DIR", xdg, 1);
    setenv("DBUS_SESSION_BUS_ADDRESS", dbus, 1);

    execl(path, "Volume.sh", flag, (char*)NULL);
    fprintf(stderr, "execl failed: %s (%s)\n", path, strerror(errno));
    _exit(127);
}

static const char* resolve_scripts_dir(char out[PATH_MAX]) {
    const char *dir = getenv("SCRIPTS_DIR");
    if (dir && *dir) return dir;

    const char *sudo_user = getenv("SUDO_USER");
    if (sudo_user && *sudo_user) {
        struct passwd *pw = getpwnam(sudo_user);
        if (pw && pw->pw_dir && *pw->pw_dir) {
            snprintf(out, PATH_MAX, "%s/.config/hypr/scripts", pw->pw_dir);
            return out;
        }
    }

    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(out, PATH_MAX, "%s/.config/hypr/scripts", home);
        return out;
    }

    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_dir && *pw->pw_dir) {
        snprintf(out, PATH_MAX, "%s/.config/hypr/scripts", pw->pw_dir);
        return out;
    }

    return NULL;
}


static void run_volume_script(const char* flag) {
    char dirbuf[PATH_MAX];
    const char* dir = resolve_scripts_dir(dirbuf);
    if (!dir) { fprintf(stderr, "Could not resolve scripts dir\n"); return; }

    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/Volume.sh", dir);
    if (n < 0 || n >= (int)sizeof(path)) { fprintf(stderr, "Path too long\n"); return; }

    if (access(path, X_OK) != 0) {
        fprintf(stderr, "Volume.sh not executable/not found: %s (%s)\n", path, strerror(errno));
        return;
    }

    const char* user = pick_target_user();
    if (!user) {
        fprintf(stderr, "Running as root but TARGET_USER not set (systemd case).\n");
        return;
    }

    pid_t pid = fork();
    if (pid == 0) {
        exec_as_user(user, path, flag);
    } else if (pid < 0) {
        fprintf(stderr, "fork failed: %s\n", strerror(errno));
    }
}


static void do_action(unsigned int gpio_offset) {
	switch(gpio_offset) {
		default:
		case 22:
			run_volume_script("--inc");
			break;
		case 27:
			run_volume_script("--dec");
			break;
		case 17:
			run_volume_script("--toggle");
			break;
	}
}

static void usage(const char *argv0) {
    fprintf(stderr, "Usage: %s [--chip /dev/gpiochip4] [--debounce-ms 60]\n", argv0);
}

int main(int argc, char **argv) {
    const char *chip_path = "/dev/gpiochip4";
    unsigned long debounce_ms = 60;

    static struct option opts[] = {
        {"chip", required_argument, 0, 'c'},
        {"debounce-ms", required_argument, 0, 'd'},
        {"help", no_argument, 0, 'h'},
        {0,0,0,0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "c:d:h", opts, NULL)) != -1) {
        if (opt == 'c') chip_path = optarg;
        else if (opt == 'd') debounce_ms = strtoul(optarg, NULL, 10);
        else { usage(argv[0]); return (opt == 'h') ? 0 : 1; }
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
	signal(SIGCHLD, SIG_IGN);

    const unsigned int pins[] = {17, 27, 22};
    const size_t pin_count = sizeof(pins) / sizeof(pins[0]);

    struct gpiod_chip *chip = gpiod_chip_open(chip_path);
    if (!chip) {
        fprintf(stderr, "gpiod_chip_open(%s) failed: %s\n", chip_path, strerror(errno));
        return 1;
    }

    struct gpiod_line_settings *st = gpiod_line_settings_new();
    struct gpiod_line_config *cfg = gpiod_line_config_new();
    struct gpiod_request_config *rc = gpiod_request_config_new();
    if (!st || !cfg || !rc) {
        fprintf(stderr, "gpiod alloc failed\n");
        return 1;
    }

    gpiod_request_config_set_consumer(rc, "pi5-macropad-volume");

    gpiod_line_settings_set_direction(st, GPIOD_LINE_DIRECTION_INPUT);
    gpiod_line_settings_set_bias(st, GPIOD_LINE_BIAS_PULL_UP);
    gpiod_line_settings_set_edge_detection(st, GPIOD_LINE_EDGE_FALLING);

    // Kernel debounce if supported
    gpiod_line_settings_set_debounce_period_us(st, debounce_ms * 1000ul);

    if (gpiod_line_config_add_line_settings(cfg, pins, pin_count, st) != 0) {
        fprintf(stderr, "gpiod_line_config_add_line_settings failed: %s\n", strerror(errno));
        return 1;
    }

    struct gpiod_line_request *req = gpiod_chip_request_lines(chip, rc, cfg);
    if (!req) {
        fprintf(stderr, "gpiod_chip_request_lines failed: %s\n", strerror(errno));
        return 1;
    }

    struct gpiod_edge_event_buffer *buf = gpiod_edge_event_buffer_new(16);
    if (!buf) {
        fprintf(stderr, "edge event buffer alloc failed\n");
        return 1;
    }

    uint64_t last_fire_ns[64] = {0};
    const uint64_t min_gap_ns = debounce_ms * 1000000ull;

    fprintf(stderr, "Listening on %s (GPIO 17=down, 27=mute, 22=up). Ctrl+C to stop.\n", chip_path);

    while (g_running) {
		int64_t timeout_ns = 1000000000LL;
        int w = gpiod_line_request_wait_edge_events(req, timeout_ns);
        if (w < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "wait_edge_events error: %s\n", strerror(errno));
            break;
        }
        if (w == 0) continue;

        int n = gpiod_line_request_read_edge_events(req, buf, 16);
        if (n < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "read_edge_events error: %s\n", strerror(errno));
            break;
        }

        uint64_t t = now_ns();

        for (int i = 0; i < n; i++) {
            struct gpiod_edge_event *ev = gpiod_edge_event_buffer_get_event(buf, i);
            if (!ev) continue;

            if (gpiod_edge_event_get_event_type(ev) != GPIOD_EDGE_EVENT_FALLING_EDGE)
                continue;

            unsigned int off = gpiod_edge_event_get_line_offset(ev);

            if (off < 64) {
                if (last_fire_ns[off] && (t - last_fire_ns[off]) < min_gap_ns)
                    continue;
                last_fire_ns[off] = t;
            }

            do_action(off);
        }
    }

    gpiod_edge_event_buffer_free(buf);
    gpiod_line_request_release(req);
    gpiod_request_config_free(rc);
    gpiod_line_config_free(cfg);
    gpiod_line_settings_free(st);
    gpiod_chip_close(chip);
    return 0;
}


#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define BOOT_CHIP_LABEL "3020000.gpio"
#define BOOT_OFFSET 30U
#define POLL_MS 50

static char *read_stdin(void)
{
	size_t cap = 4096;
	size_t len = 0;
	char *buf = malloc(cap);
	if (!buf)
		return NULL;
	for (;;) {
		if (len + 512 >= cap) {
			char *next = realloc(buf, cap * 2);
			if (!next) {
				free(buf);
				return NULL;
			}
			buf = next;
			cap *= 2;
		}
		ssize_t n = read(STDIN_FILENO, buf + len, cap - len - 1);
		if (n < 0) {
			free(buf);
			return NULL;
		}
		if (n == 0)
			break;
		len += (size_t)n;
	}
	buf[len] = 0;
	return buf;
}

static const char *json_string(const char *json, const char *key, char *out, size_t out_len)
{
	char needle[64];
	snprintf(needle, sizeof(needle), "\"%s\"", key);
	const char *found = strstr(json ? json : "", needle);
	if (!found)
		return NULL;
	found = strchr(found + strlen(needle), '"');
	if (!found)
		return NULL;
	found++;
	size_t i = 0;
	while (found[i] && found[i] != '"' && i + 1 < out_len) {
		out[i] = found[i];
		i++;
	}
	out[i] = 0;
	return out;
}

static int call_oled(const char *method, const char *arg, char *reply, size_t reply_len)
{
	sd_bus *bus = NULL;
	sd_bus_error error = SD_BUS_ERROR_NULL;
	sd_bus_message *message = NULL;
	int r = sd_bus_open_system(&bus);
	if (r < 0)
		return r;
	r = sd_bus_call_method(bus, "org.onekvm.Screen", "/org/onekvm/Screen",
			       "org.onekvm.Screen", method, &error, &message, "s", arg);
	if (r >= 0 && reply && reply_len && message) {
		const char *id = NULL;
		if (sd_bus_message_read(message, "s", &id) >= 0 && id)
			snprintf(reply, reply_len, "%s", id);
	}
	sd_bus_error_free(&error);
	sd_bus_message_unref(message);
	sd_bus_unref(bus);
	return r;
}

static int file_exists(const char *path)
{
	return path && path[0] && access(path, F_OK) == 0;
}

static int evdev_boot_pressed(void)
{
	DIR *dir = opendir("/dev/input");
	if (!dir)
		return 0;
	int pressed = 0;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		char path[64];
		if (strncmp(entry->d_name, "event", 5) != 0)
			continue;
		if (snprintf(path, sizeof(path), "/dev/input/%s", entry->d_name) >= (int)sizeof(path))
			continue;
		int fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			continue;
		unsigned char bits[(KEY_MAX + 7) / 8];
		memset(bits, 0, sizeof(bits));
		if (ioctl(fd, EVIOCGKEY(sizeof(bits)), bits) == 0) {
			unsigned int code = KEY_DISPLAYTOGGLE;
			if (bits[code / 8] & (1U << (code % 8)))
				pressed = 1;
		}
		close(fd);
		if (pressed)
			break;
	}
	closedir(dir);
	return pressed;
}

static int gpiochip_boot_pressed(void)
{
	DIR *dir = opendir("/dev");
	if (!dir)
		return 0;
	int pressed = 0;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		char path[64];
		if (strncmp(entry->d_name, "gpiochip", 8) != 0)
			continue;
		if (snprintf(path, sizeof(path), "/dev/%s", entry->d_name) >= (int)sizeof(path))
			continue;
		int fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			continue;
		struct gpiochip_info info;
		memset(&info, 0, sizeof(info));
		if (ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info) < 0 ||
		    strcmp(info.label, BOOT_CHIP_LABEL) != 0) {
			close(fd);
			continue;
		}
		if (BOOT_OFFSET >= info.lines) {
			close(fd);
			break;
		}
		struct gpiohandle_request req;
		memset(&req, 0, sizeof(req));
		req.lineoffsets[0] = BOOT_OFFSET;
		req.flags = GPIOHANDLE_REQUEST_INPUT | GPIOHANDLE_REQUEST_ACTIVE_LOW;
		req.lines = 1;
		if (ioctl(fd, GPIO_GET_LINEHANDLE_IOCTL, &req) >= 0) {
			struct gpiohandle_data data;
			memset(&data, 0, sizeof(data));
			if (ioctl(req.fd, GPIOHANDLE_GET_LINE_VALUES_IOCTL, &data) == 0)
				pressed = data.values[0] != 0;
			close(req.fd);
		}
		close(fd);
		break;
	}
	closedir(dir);
	return pressed;
}

static int boot_pressed(void)
{
	return evdev_boot_pressed() || gpiochip_boot_pressed();
}

static void print_result(const char *result)
{
	printf("{\"response\":\"\",\"result\":\"%s\"}\n", result);
}

static int run_confirm(const char *json)
{
	char cancel_path[256] = {0};
	char alert_id[32] = {0};
	json_string(json, "cancel_path", cancel_path, sizeof(cancel_path));
	const char *alert =
	    "{\"title\":\"OneKVM\",\"body\":\"Press BOOT to confirm login\",\"ttl_ms\":120000}";
	(void)call_oled("ShowAlert", alert, alert_id, sizeof(alert_id));
	int was_down = boot_pressed();
	for (int i = 0; i < 120000 / POLL_MS; i++) {
		if (file_exists(cancel_path)) {
			(void)call_oled("Dismiss", alert_id, NULL, 0);
			print_result("cancelled");
			return 0;
		}
		int down = boot_pressed();
		if (down && !was_down) {
			(void)call_oled("Dismiss", alert_id, NULL, 0);
			print_result("ok");
			return 0;
		}
		was_down = down;
		struct timespec ts = {.tv_sec = 0, .tv_nsec = POLL_MS * 1000000L};
		nanosleep(&ts, NULL);
	}
	(void)call_oled("Dismiss", alert_id, NULL, 0);
	print_result("timeout");
	return 0;
}

static int run_cancel(const char *json)
{
	(void)json;
	(void)call_oled("Dismiss", "", NULL, 0);
	print_result("ok");
	return 0;
}

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--health") == 0)
		return 0;
	char *json = read_stdin();
	if (!json) {
		print_result("deny");
		return 0;
	}
	int status = 0;
	if (argc > 1 && strcmp(argv[1], "cancel") == 0)
		status = run_cancel(json);
	else
		status = run_confirm(json);
	free(json);
	return status;
}

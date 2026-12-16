#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <clog.h>

enum mock_write_mode {
	MOCK_WRITE_SHORT_AND_EINTR,
	MOCK_WRITE_ZERO,
	MOCK_WRITE_EPIPE,
};

static enum mock_write_mode g_mode = MOCK_WRITE_SHORT_AND_EINTR;
static int g_call_count = 0;
static int g_last_fd = -1;
static char g_captured[4096];
static size_t g_captured_len = 0;

static void reset_mock(enum mock_write_mode mode) {
	g_mode = mode;
	g_call_count = 0;
	g_last_fd = -1;
	g_captured_len = 0;
	memset(g_captured, 0, sizeof(g_captured));
}

static ssize_t mock_write(int fd, const void* buf, size_t count) {
	g_call_count++;
	g_last_fd = fd;
	if (g_call_count > 10000) {
		fprintf(stderr, "mock_write called too many times (possible infinite loop)\n");
		abort();
	}

	if (g_mode == MOCK_WRITE_ZERO) {
		return 0;
	}
	if (g_mode == MOCK_WRITE_EPIPE) {
		errno = EPIPE;
		return -1;
	}

	/* Inject EINTR on every second call to verify retry without losing progress. */
	if (g_call_count == 2) {
		errno = EINTR;
		return -1;
	}

	size_t chunk = count < 2 ? count : 2;
	if (g_captured_len + chunk < sizeof(g_captured)) {
		memcpy(g_captured + g_captured_len, buf, chunk);
		g_captured_len += chunk;
		g_captured[g_captured_len] = '\0';
	}
	return (ssize_t)chunk;
}

#define write mock_write
#include "../src/clog.c"
#undef write

static void call_vlog(
	void (*fn)(const char*, const char*, va_list),
	const char* module,
	const char* format,
	...) {
	va_list args;
	va_start(args, format);
	fn(module, format, args);
	va_end(args);
}

static int assert_message(
	const char* label,
	void (*fn)(const char*, const char*, va_list),
	int expected_fd,
	const char* module,
	const char* payload,
	const char* expected_output) {
	reset_mock(MOCK_WRITE_SHORT_AND_EINTR);
	call_vlog(fn, module, "%s", payload);
	if (g_last_fd != expected_fd) {
		fprintf(stderr, "FAIL %s: expected fd %d, got %d\n", label, expected_fd, g_last_fd);
		return 1;
	}
	if (g_captured_len != strlen(expected_output) ||
	    memcmp(g_captured, expected_output, g_captured_len) != 0) {
		fprintf(
			stderr,
			"FAIL %s: expected \"%s\" (%zu bytes), got \"%s\" (%zu bytes)\n",
			label,
			expected_output,
			strlen(expected_output),
			g_captured,
			g_captured_len);
		return 1;
	}
	return 0;
}

int main(void) {
	int failures = 0;

	/* Verify all five POSIX logging paths handle short writes and EINTR. */
	failures += assert_message("fatal", clog_vlog_fatal, STDERR_FILENO, "repro", "hello", "Fatal error in repro: hello\n");
	failures += assert_message("error", clog_vlog_error, STDERR_FILENO, "repro", "hello", "Error in repro: hello\n");
	failures += assert_message("warning", clog_vlog_warning, STDERR_FILENO, "repro", "hello", "Warning in repro: hello\n");
	failures += assert_message("info", clog_vlog_info, STDOUT_FILENO, "repro", "hello", "Note (repro): hello\n");
	failures += assert_message("debug", clog_vlog_debug, STDOUT_FILENO, "repro", "hello", "Debug (repro): hello\n");

	/* Verify heap-allocated messages (> CLOG_STACK_BUFFER_SIZE) also write completely. */
	char long_payload[1200];
	memset(long_payload, 'x', sizeof(long_payload) - 1);
	long_payload[sizeof(long_payload) - 1] = '\0';
	char expected_long[1300];
	snprintf(expected_long, sizeof(expected_long), "Note (repro): %s\n", long_payload);
	failures += assert_message("info-heap", clog_vlog_info, STDOUT_FILENO, "repro", long_payload, expected_long);

	/* Verify zero-byte return terminates cleanly without looping. */
	reset_mock(MOCK_WRITE_ZERO);
	call_vlog(clog_vlog_info, "repro", "%s", "hello");
	if (g_call_count != 1) {
		fprintf(stderr, "FAIL zero-return: expected 1 write call, got %d\n", g_call_count);
		failures++;
	}

	/* Verify permanent error (non-EINTR) terminates cleanly without looping. */
	reset_mock(MOCK_WRITE_EPIPE);
	call_vlog(clog_vlog_error, "repro", "%s", "hello");
	if (g_call_count != 1) {
		fprintf(stderr, "FAIL epipe: expected 1 write call, got %d\n", g_call_count);
		failures++;
	}

	return failures == 0 ? 0 : 1;
}

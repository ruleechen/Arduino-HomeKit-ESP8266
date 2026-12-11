/*
 * Regression test for the HAP frame decryption path.
 *
 * The two implementations under test are extracted from the real source
 * file (working tree vs. git HEAD) by build.sh, not copied by hand, so
 * the test exercises exactly the code that ships:
 *
 *   decrypt_old / client_process_old : src/arduino_homekit_server.cpp @ HEAD
 *   decrypt_new / client_process_new : src/arduino_homekit_server.cpp (working tree)
 *
 * The cipher is replaced by a reversible XOR "encryption" so the test can
 * check that the plaintext is reassembled correctly no matter how the TCP
 * stream is fragmented.
 *
 * What this caught in the old implementation:
 *
 *   - the required-plaintext size was computed as
 *         payload_size / block_size * 1024 + payload_size % block_size - 18
 *     which underflows to ~2^64 when the remainder is < 18. The malloc
 *     then fails and the following decrypt writes through a NULL pointer
 *     (SIGSEGV).
 *   - the size was an estimate, not the number of bytes actually
 *     decrypted, so the HTTP parser was fed uninitialized heap - 18
 *     bytes too many even for a message that arrived in one piece.
 *   - every chunk was decrypted into the start of the output buffer, so
 *     only the last chunk survived.
 *   - the bytes of a frame that had not fully arrived were not kept and
 *     not combined with the next read.
 *
 * See extras/test/build.sh.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <sys/wait.h>

typedef unsigned char byte;

/* ------------------------------------------------------------------ */
/* minimal stubs for the parts of the Arduino framework that are used  */
/* ------------------------------------------------------------------ */

#define CLIENT_DEBUG(...) do {} while (0)
#define CLIENT_ERROR(...) do {} while (0)
#define CLIENT_INFO(...) do {} while (0)
#define ERROR(...) do {} while (0)

struct WiFiClient {
	const byte *stream;
	size_t stream_len;
	size_t pos;
	size_t chunk;		/* max bytes returned by one read() */
	bool connected_flag;

	int available() {
		return (int) (stream_len - pos);
	}
	size_t read(byte *buf, size_t size) {
		size_t n = stream_len - pos;
		if (n > size)
			n = size;
		if (n > chunk)
			n = chunk;
		memcpy(buf, stream + pos, n);
		pos += n;
		return n;
	}
	bool connected() {
		return connected_flag;
	}
	void stop() {
	}
};

struct http_parser {
	int dummy;
};

struct http_parser_settings {
	int dummy;
};

static http_parser_settings homekit_http_parser_settings;

typedef struct _client_context_t {
	void *server;
	WiFiClient *socket;

	byte data[1024 + 18];
	size_t data_size;
	size_t data_available;

	bool encrypted;
	byte read_key[32];
	byte write_key[32];
	int count_reads;
	int count_writes;

	bool disconnect;
	http_parser parser;
} client_context_t;

static client_context_t *current_client_context = NULL;

/* everything the HTTP parser is fed */
static byte g_plain[262144];
static size_t g_plain_len = 0;
static int g_closed = 0;

static void print_binary(const char *name, const byte *data, size_t size) {
	(void) name;
	(void) data;
	(void) size;
}

static void homekit_server_close_client(void *server, client_context_t *context) {
	(void) server;
	(void) context;
	g_closed++;
}

static size_t http_parser_execute(http_parser *parser,
		const http_parser_settings *settings, const char *data, size_t len) {
	(void) parser;
	(void) settings;
	if (len) {
		memcpy(g_plain + g_plain_len, data, len);
		g_plain_len += len;
	}
	return len;
}

/* ------------------------------------------------------------------ */
/* fake crypto: plaintext = ciphertext XOR keystream                   */
/* ------------------------------------------------------------------ */

static int crypto_chacha20poly1305_decrypt(
		const byte *key, const byte *nonce, const byte *aad, size_t aad_size,
		const byte *message, size_t message_size, byte *decrypted, size_t *decrypted_size) {
	(void) nonce;
	(void) aad_size;
	if (message_size <= 16)
		return -2;
	if (decrypted_size == NULL)
		return -1;
	size_t len = message_size - 16;
	if (*decrypted_size < len) {
		*decrypted_size = len;
		return -2;
	}
	*decrypted_size = len;
	for (size_t i = 0; i < len; i++) {
		decrypted[i] = message[i] ^ (byte) (key[i % 32] ^ aad[0] ^ aad[1] ^ (byte) (i * 7));
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* the implementations under test                                     */
/* ------------------------------------------------------------------ */

#include "decrypt_old.inc"
#include "client_process_old.inc"
#include "decrypt_new.inc"
#include "client_process_new.inc"

/* ------------------------------------------------------------------ */
/* test driver                                                         */
/* ------------------------------------------------------------------ */

#define BLOCK_SIZE (1024 + 16 + 2)

static void make_frame(byte *out, const byte *plain, size_t plain_size, const byte *key) {
	out[0] = (byte) (plain_size % 256);
	out[1] = (byte) (plain_size / 256);
	for (size_t i = 0; i < plain_size; i++) {
		out[2 + i] = plain[i] ^ (byte) (key[i % 32] ^ out[0] ^ out[1] ^ (byte) (i * 7));
	}
	for (size_t i = 0; i < 16; i++) {
		out[2 + plain_size + i] = (byte) (0x5A + i);
	}
}

typedef struct {
	int ok;
	size_t len;
	int closed;
	size_t consumed;
} report_t;

int main(void) {
	static byte stream[BLOCK_SIZE * 4];
	static byte expected[262144];
	size_t sizes[3] = { 40, 1024, 7 };
	byte key[32];
	size_t off = 0, expected_len = 0;

	for (int k = 0; k < 32; k++)
		key[k] = (byte) (k * 3);

	for (int i = 0; i < 3; i++) {
		byte plain[1200];
		for (size_t j = 0; j < sizes[i]; j++)
			plain[j] = (byte) (i * 31 + j);
		make_frame(stream + off, plain, sizes[i], key);
		off += sizes[i] + 18;
		memcpy(expected + expected_len, plain, sizes[i]);
		expected_len += sizes[i];
	}
	size_t stream_len = off;

	/* Fragment the stream in every interesting way. */
	size_t reads[10] = { 1, 2, 17, 18, 100, 1042, 1060, 1080, 1125, stream_len };
	int old_pass = 0, old_fail = 0, new_pass = 0, new_fail = 0;

	for (size_t ri = 0; ri < sizeof(reads) / sizeof(reads[0]); ri++) {
		int old_pipe[2], new_pipe[2];
		pid_t old_pid, new_pid;
		int old_status = 0, new_status = 0;
		report_t ro, rn;

		if (pipe(old_pipe) || pipe(new_pipe))
			return 2;

		old_pid = fork();
		if (old_pid == 0) {
			close(old_pipe[0]);
			WiFiClient sock;
			memset(&sock, 0, sizeof(sock));
			sock.stream = stream;
			sock.stream_len = stream_len;
			sock.chunk = reads[ri];
			sock.connected_flag = true;

			client_context_t ctx;
			memset(&ctx, 0, sizeof(ctx));
			ctx.socket = &sock;
			ctx.data_size = sizeof(ctx.data);
			ctx.encrypted = true;
			memcpy(ctx.write_key, key, sizeof(key));

			g_plain_len = 0;
			g_closed = 0;
			int calls = 0;
			while (sock.pos < stream_len && calls++ < 10000) {
				client_process_old(&ctx);
			}
			ro.ok = (!g_closed && g_plain_len == expected_len
					&& memcmp(g_plain, expected, expected_len) == 0);
			ro.len = g_plain_len;
			ro.closed = g_closed;
			ro.consumed = sock.pos;
			write(old_pipe[1], &ro, sizeof(ro));
			close(old_pipe[1]);
			_exit(0);
		}
		close(old_pipe[1]);

		new_pid = fork();
		if (new_pid == 0) {
			close(new_pipe[0]);
			WiFiClient sock;
			memset(&sock, 0, sizeof(sock));
			sock.stream = stream;
			sock.stream_len = stream_len;
			sock.chunk = reads[ri];
			sock.connected_flag = true;

			client_context_t ctx;
			memset(&ctx, 0, sizeof(ctx));
			ctx.socket = &sock;
			ctx.data_size = sizeof(ctx.data);
			ctx.encrypted = true;
			memcpy(ctx.write_key, key, sizeof(key));

			g_plain_len = 0;
			g_closed = 0;
			int calls = 0;
			while (sock.pos < stream_len && calls++ < 10000) {
				client_process_new(&ctx);
			}
			rn.ok = (!g_closed && g_plain_len == expected_len
					&& memcmp(g_plain, expected, expected_len) == 0);
			rn.len = g_plain_len;
			rn.closed = g_closed;
			rn.consumed = sock.pos;
			write(new_pipe[1], &rn, sizeof(rn));
			close(new_pipe[1]);
			_exit(0);
		}
		close(new_pipe[1]);

		memset(&ro, 0, sizeof(ro));
		memset(&rn, 0, sizeof(rn));
		read(old_pipe[0], &ro, sizeof(ro));
		read(new_pipe[0], &rn, sizeof(rn));
		waitpid(old_pid, &old_status, 0);
		waitpid(new_pid, &new_status, 0);

		int old_crashed = !WIFEXITED(old_status) || WEXITSTATUS(old_status) != 0;
		int new_crashed = !WIFEXITED(new_status) || WEXITSTATUS(new_status) != 0;

		printf("socket chunk=%-6zu old: %-8s new: %-8s", reads[ri],
				old_crashed ? "CRASH" : (ro.ok ? "PASS" : "FAIL"),
				new_crashed ? "CRASH" : (rn.ok ? "PASS" : "FAIL"));
		if (!old_crashed && !ro.ok)
			printf("   [old: plain=%zu expected=%zu closed=%d]", ro.len, expected_len, ro.closed);
		if (!new_crashed && !rn.ok)
			printf("   [new: plain=%zu expected=%zu closed=%d]", rn.len, expected_len, rn.closed);
		printf("\n");

		old_crashed || !ro.ok ? old_fail++ : old_pass++;
		new_crashed || !rn.ok ? new_fail++ : new_pass++;
	}

	printf("\nold: %d pass / %d fail\nnew: %d pass / %d fail\n",
			old_pass, old_fail, new_pass, new_fail);
	return (new_fail == 0 && old_fail > 0) ? 0 : 1;
}

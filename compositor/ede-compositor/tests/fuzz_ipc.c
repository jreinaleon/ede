// SPDX-License-Identifier: GPL-2.0-or-later
// One round of fuzzing over the whole untrusted path of the IPC: framing, parsing and the
// splitting of `exec` arguments. Used by the smoke test (always, with a fixed seed) and as a
// libFuzzer target (-DEDE_FUZZ=ON, clang): LLVMFuzzerTestOneInput.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ipc_parse.h"

static bool on_line(void *user, const char *line, size_t length)
{
	int *lines = user;
	(*lines)++;
	if (line == nullptr) {
		return true;
	}
	struct ipc_command command;
	const char *reason = ipc_parse_line(line, length, &command);
	if (reason == nullptr && command.type == IPC_BIND && strcmp(command.action, "exec") == 0) {
		char *argv[IPC_ARGS_MAX + 1];
		ipc_split_args(command.text, argv, IPC_ARGS_MAX);
	}
	return true;
}

// Feeds the input in two pieces, so that the framer is also cut in the middle of a line.
int ede_fuzz_one(const uint8_t *data, size_t size)
{
	struct ipc_framer framer = {};
	int lines = 0;
	size_t cut = size > 0 ? data[0] % (size + 1) : 0;
	ipc_framer_feed(&framer, (const char *)data, cut, on_line, &lines);
	ipc_framer_feed(&framer, (const char *)data + cut, size - cut, on_line, &lines);
	return 0;
}

#ifdef EDE_LIBFUZZER
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	return ede_fuzz_one(data, size);
}
#endif

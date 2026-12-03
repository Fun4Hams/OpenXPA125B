# keys

Put the AES-256 key for `.xgf` update files here as `AES-256.key`
(32 raw bytes, or 64 hex characters).

The key is not distributed with this project. See "The update-file key" in the top-level
[`README.md`](../README.md) for how to extract it from your own amplifier.

Everything in this folder except this README is ignored by git. Never commit a key.

The build looks for `keys/AES-256.key` by default. To use another location, set the
environment variable `XPA_AES_KEY` (PlatformIO) or `make KEY=/path/to/key` (Makefile).

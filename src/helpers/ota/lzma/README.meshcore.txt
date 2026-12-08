Vendored LZMA decoder
=====================

Source  : 7-Zip / LZMA SDK, https://github.com/ip7z/7zip (C/ directory), version 26.06 (2026-11-06)
Files   : LzmaDec.c, LzmaDec.h, 7zTypes.h, Compiler.h, Precomp.h (unchanged)
License : public domain (Igor Pavlov), as stated in each file.

Used by src/helpers/ota/OtaLzmaReader.h for codec 3 (CODEC_DETOOLS_SEQUENTIAL_LZMA, ESP32): the
.mota payload is a detools sequential patch compressed as one LZMA "alone" stream, decompressed as
detools reads it. Only the decoder is vendored; deltas are made by tools/mota/make_delta.py with
Python's lzma module.

Built only where an env lists it (+<helpers/ota/lzma/LzmaDec.c>): the ESP32 OTA envs.
To update: copy the five files again from a 7-Zip release's C/ directory.

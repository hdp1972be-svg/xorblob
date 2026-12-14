#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
/*
 * xorblob.c - reversible last-byte-key XOR blob obfuscator
 *
 * Format:
 *   blob[0] = original input's final byte (the key)
 *   blob[i+1] = input[i] XOR key, for 0 <= i < original_size-1
 *
 * Decode:
 *   output[i] = blob[i+1] XOR blob[0]
 *   output[last] = blob[0]
 *
 * The encoded file has exactly the same size as the original.
 * This is obfuscation, not encryption.
 *
 * Build:
 *   Linux:   cc -O2 -Wall -Wextra -std=c11 xorblob.c -o xorblob
 *   Linux static (musl): musl-gcc -O2 -static -s -Wall -Wextra -std=c11 xorblob.c -o xorblob
 *   Windows: x86_64-w64-mingw32-gcc -O2 -static -s -Wall -Wextra -std=c11 xorblob.c -o xorblob.exe
 *   macOS:   compile with an Apple-targeting cross toolchain + macOS SDK (e.g. osxcross).
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#if defined(_WIN32)
#  include <io.h>
#  define fseek64 _fseeki64
#  define ftell64 _ftelli64
#else
#  define fseek64 fseeko
#  define ftell64 ftello
#endif

#ifndef _WIN32
#  include <sys/types.h>
#endif

#include <time.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define NOISE_WIDTH  1920
#define NOISE_HEIGHT 1080
#define NOISE_CHANNELS 3

#define BUFFER_SIZE (1024u * 1024u)

static int fail(const char *message, FILE *in, FILE *out) {
    fprintf(stderr, "xorblob: %s\n", message);
    if (in) fclose(in);
    if (out) fclose(out);
    return 1;
}

static int generate_noise(void) {
    const int width = NOISE_WIDTH;
    const int height = NOISE_HEIGHT;
    const int channels = NOISE_CHANNELS;

    size_t size = (size_t)width * height * channels;
    unsigned char *pixels = malloc(size);

    if (!pixels) {
        fprintf(stderr, "xorblob: cannot allocate noise image\n");
        return 1;
    }

    /* Seed the pseudo-random generator. */
    srand((unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)pixels);

    for (size_t i = 0; i < size; ++i) {
        pixels[i] = (unsigned char)(rand() % 256);
    }

    int result = stbi_write_jpg(
        "noise.jpg",
        width,
        height,
        channels,
        pixels,
        95
    );

    free(pixels);

    if (!result) {
        fprintf(stderr, "xorblob: failed to write noise.jpg\n");
        return 1;
    }

    printf("Generated noise.jpg (%dx%d RGB)\n", width, height);

    return 0;
}

static int encode_file(const char *input, const char *output) {
    FILE *in = NULL, *out = NULL;
    unsigned char buffer[BUFFER_SIZE];
    unsigned char key;
    int64_t size, remaining;

    in = fopen(input, "rb");
    if (!in) return fail("cannot open input file", NULL, NULL);

    if (fseek64(in, 0, SEEK_END) != 0)
        return fail("cannot seek input file", in, NULL);

    {
#if defined(_WIN32)
        __int64 pos = ftell64(in);
#else
        off_t pos = ftell64(in);
#endif
        if (pos < 0) return fail("cannot determine input size", in, NULL);
        size = (int64_t)pos;
    }

    if (size < 1) return fail("empty input: at least one byte is required", in, NULL);
    if (fseek64(in, -1, SEEK_END) != 0)
        return fail("cannot read final input byte", in, NULL);
    {
        int c = fgetc(in);
        if (c == EOF) return fail("cannot read final input byte", in, NULL);
        key = (unsigned char)c;
    }

    if (fseek64(in, 0, SEEK_SET) != 0)
        return fail("cannot rewind input file", in, NULL);

    out = fopen(output, "wb");
    if (!out) return fail("cannot open output file", in, NULL);

    if (fputc(key, out) == EOF)
        return fail("write error", in, out);

    remaining = size - 1;
    while (remaining > 0) {
        size_t want = remaining > (int64_t)sizeof(buffer)
                    ? sizeof(buffer) : (size_t)remaining;
        size_t got = fread(buffer, 1, want, in);
        if (got != want) return fail("read error or unexpected end of input", in, out);

        for (size_t i = 0; i < got; ++i) buffer[i] ^= key;
        if (fwrite(buffer, 1, got, out) != got)
            return fail("write error", in, out);

        remaining -= (int64_t)got;
    }

    if (fclose(in) != 0) {
        in = NULL;
        return fail("error closing input file", NULL, out);
    }
    in = NULL;
    if (fclose(out) != 0) {
        out = NULL;
        return fail("error closing output file", NULL, NULL);
    }
    return 0;
}

static int decode_file(const char *input, const char *output) {
    FILE *in = NULL, *out = NULL;
    unsigned char buffer[BUFFER_SIZE];
    int c;

    in = fopen(input, "rb");
    if (!in) return fail("cannot open input blob", NULL, NULL);

    c = fgetc(in);
    if (c == EOF) return fail("empty input blob", in, NULL);
    unsigned char key = (unsigned char)c;

    out = fopen(output, "wb");
    if (!out) return fail("cannot open output file", in, NULL);

    while (1) {
        size_t got = fread(buffer, 1, sizeof(buffer), in);
        if (got > 0) {
            for (size_t i = 0; i < got; ++i) buffer[i] ^= key;
            if (fwrite(buffer, 1, got, out) != got)
                return fail("write error", in, out);
        }
        if (got < sizeof(buffer)) {
            if (ferror(in)) return fail("read error", in, out);
            break;
        }
    }

    /* The key is the original file's final byte. */
    if (fputc(key, out) == EOF)
        return fail("write error", in, out);

    if (fclose(in) != 0) {
        in = NULL;
        return fail("error closing input file", NULL, out);
    }
    in = NULL;
    if (fclose(out) != 0) {
        out = NULL;
        return fail("error closing output file", NULL, NULL);
    }
    return 0;
}

static void usage(const char *program) {
    fprintf(stderr,
        "Usage:\n"
        "  %s encode <input> <blob>\n"
        "  %s decode <blob> <output>\n",
        program, program);
}

int main(int argc, char **argv) {

    /* No arguments: generate random noise image. */
    if (argc == 1) {
        return generate_noise();
    }

    if (argc != 4) {
        usage(argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "encode") == 0)
        return encode_file(argv[2], argv[3]);

    if (strcmp(argv[1], "decode") == 0)
        return decode_file(argv[2], argv[3]);

    usage(argv[0]);
    return 2;
}

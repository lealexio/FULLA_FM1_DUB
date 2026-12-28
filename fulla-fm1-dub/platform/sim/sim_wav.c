#include <stdio.h>
#include <stdint.h>
#include "fulla_types.h"
#include "machines/njd_siren.h"

/* Minimal zero-dependency WAV renderer to test core DSP on any PC */
static void write_u32_le(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF),
                     (uint8_t)((v >> 16) & 0xFF), (uint8_t)((v >> 24) & 0xFF) };
    fwrite(b, 1, 4, f);
}

static void write_u16_le(FILE *f, uint16_t v) {
    uint8_t b[2] = { (uint8_t)(v & 0xFF), (uint8_t)((v >> 8) & 0xFF) };
    fwrite(b, 1, 2, f);
}

int main(void) {
    const uint32_t sr = FULLA_SAMPLE_RATE;
    const uint32_t total_frames = sr * 3u; /* 3 seconds */
    const uint32_t data_bytes = total_frames * FULLA_CHANNELS * sizeof(int16_t);

    njd_siren_state_t siren;
    FULLA_MACHINE_NJD.init(&siren, (float)sr);
    FULLA_MACHINE_NJD.note_on(&siren, 60, 127); /* C4 */

    FILE *f = fopen("njd_test_24k.wav", "wb");
    if (!f) {
        fprintf(stderr, "Failed to open output WAV file\n");
        return 1;
    }

    fwrite("RIFF", 1, 4, f);
    write_u32_le(f, 36u + data_bytes);
    fwrite("WAVEfmt ", 1, 8, f);
    write_u32_le(f, 16u);
    write_u16_le(f, 1u); /* PCM */
    write_u16_le(f, FULLA_CHANNELS);
    write_u32_le(f, sr);
    write_u32_le(f, sr * FULLA_CHANNELS * sizeof(int16_t));
    write_u16_le(f, FULLA_CHANNELS * sizeof(int16_t));
    write_u16_le(f, 16u);
    fwrite("data", 1, 4, f);
    write_u32_le(f, data_bytes);

    float buf_l[FULLA_BLOCK_SIZE];
    float buf_r[FULLA_BLOCK_SIZE];
    int16_t pcm[FULLA_BLOCK_SIZE * 2u];

    uint32_t written = 0;
    while (written < total_frames) {
        if (written == sr) {
            FULLA_MACHINE_NJD.note_on(&siren, 67, 127); /* G4 */
        } else if (written == sr * 2u) {
            FULLA_MACHINE_NJD.note_off(&siren, 67);
        }

        uint32_t n = total_frames - written;
        if (n > FULLA_BLOCK_SIZE) n = FULLA_BLOCK_SIZE;

        FULLA_MACHINE_NJD.render(&siren, buf_l, buf_r, n);
        for (uint32_t i = 0; i < n; ++i) {
            float l = fulla_clampf(buf_l[i], -1.0f, 1.0f);
            float r = fulla_clampf(buf_r[i], -1.0f, 1.0f);
            pcm[i * 2u]      = (int16_t)(l * 32767.0f);
            pcm[i * 2u + 1u] = (int16_t)(r * 32767.0f);
        }
        fwrite(pcm, sizeof(int16_t) * 2u, n, f);
        written += n;
    }

    fclose(f);
    printf("Rendered njd_test_24k.wav (%u Hz stereo, 3s)\n", sr);
    return 0;
}

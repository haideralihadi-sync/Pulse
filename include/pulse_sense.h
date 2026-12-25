#ifndef PULSE_SENSE_H
#define PULSE_SENSE_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* No heap or system calls. All lengths in bytes. Input and output must not alias. */
enum ps_kind { PS_RGB=1, PS_SOUND, PS_TEXT, PS_CODE, PS_BYTES, PS_BITS, PS_SERIES };
enum { PS_DIMS=64, PS_MAX_INPUT=16384, PS_MAX_SLOTS=32 };
typedef struct { uint8_t v[PS_DIMS]; } ps_vector;
typedef struct { ps_vector center; uint8_t kind, label, count; } ps_slot;
typedef struct { int label, distance, gap; } ps_result;

/* RGB is an 8x8 interleaved image. Sound is unsigned mono 8 kHz PCM.
   Bits are one byte per bit. Series are unsigned measurements, 0..255.
   Text and code consume UTF-8 bytes. Zero-initialize the array before learning. */
int ps_encode(int kind, const uint8_t *data, size_t size, ps_vector *out);
int ps_update(ps_slot *slots, size_t n, int kind, unsigned label, const ps_vector *x);
ps_result ps_match(const ps_slot *slots, size_t n, int kind, const ps_vector *x);
size_t ps_capacity(size_t bank_bytes);

/* Board-owned driver. A callback copies into the caller's buffer, returning
   the number of bytes available. A zero or oversized return rejects the frame. */
typedef size_t (*ps_read)(void *device, uint8_t *dst, size_t capacity);
int ps_capture(int kind, ps_read read_frame, void *device, uint8_t *buf,
               size_t capacity, ps_vector *out);
#ifdef __cplusplus
}
#endif
#endif

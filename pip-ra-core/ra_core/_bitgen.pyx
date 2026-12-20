# cython: language_level=3
#
# Compiled numpy.random.BitGenerator subclass for ra_core orbit streams.
# Next callbacks are plain `cdef ... noexcept nogil` C function pointers
# wired into numpy's `bitgen_t` struct.

import operator
import numpy as np
from numpy.random import SeedSequence
from numpy.random.bit_generator import ISeedSequence

from libc.stdint cimport uint32_t, uint64_t, uint8_t
from cpython.pycapsule cimport PyCapsule_New

from numpy.random.bit_generator cimport BitGenerator, bitgen_t


cdef extern from "ra_core_engine.h" nogil:
    ctypedef struct ra_core_engine_t:
        pass
    size_t ra_core_engine_struct_size()
    ra_core_engine_t *ra_core_engine_alloc()
    void ra_core_engine_free(ra_core_engine_t *e)
    void ra_core_engine_init(ra_core_engine_t *e, uint32_t key, uint32_t addr_hi)
    void ra_core_engine_next(ra_core_engine_t *e, size_t n, uint32_t *out)
    uint32_t ra_core_engine_next_u32(ra_core_engine_t *e)
    uint64_t ra_core_engine_next_u64(ra_core_engine_t *e)
    double ra_core_engine_next_double(ra_core_engine_t *e)
    void ra_core_engine_discard(ra_core_engine_t *e, uint64_t z)
    uint64_t ra_core_engine_position(const ra_core_engine_t *e)
    void ra_core_engine_save(const ra_core_engine_t *e, uint8_t *out)
    int ra_core_engine_load(ra_core_engine_t *e, const uint8_t *in_buf)
    uint32_t ra_core_engine_key(const ra_core_engine_t *e)
    uint32_t ra_core_engine_addr_hi(const ra_core_engine_t *e)


cdef uint32_t _next_uint32(void *st) noexcept nogil:
    return ra_core_engine_next_u32(<ra_core_engine_t *>st)


cdef uint64_t _next_uint64(void *st) noexcept nogil:
    return ra_core_engine_next_u64(<ra_core_engine_t *>st)


cdef double _next_double(void *st) noexcept nogil:
    return ra_core_engine_next_double(<ra_core_engine_t *>st)


cdef uint64_t _next_raw(void *st) noexcept nogil:
    return ra_core_engine_next_u64(<ra_core_engine_t *>st)


cdef class RaCoreBitGenerator(BitGenerator):
    """numpy.random.BitGenerator backed by a continuous ra_core orbit stream.

    Supports direct coordinate seeding `RaCoreBitGenerator(key, addr_hi=0)`,
    entropy seeding `RaCoreBitGenerator()`, or `SeedSequence` seeding
    (including `.spawn()`, `.state`, and `pickle`).
    """
    cdef ra_core_engine_t *_state
    cdef readonly uint32_t key
    cdef readonly uint32_t addr_hi

    cdef void _wire_bitgen(self):
        self._bitgen.state = <void *>self._state
        self._bitgen.next_uint64 = &_next_uint64
        self._bitgen.next_uint32 = &_next_uint32
        self._bitgen.next_double = &_next_double
        self._bitgen.next_raw = &_next_raw
        self._ctypes = None
        self._cffi = None
        self.capsule = PyCapsule_New(<void *>&self._bitgen, "BitGenerator", NULL)

    def __cinit__(self, *args, **kwargs):
        self._state = ra_core_engine_alloc()
        if self._state == NULL:
            raise MemoryError("failed to allocate 64-byte aligned ra_core_engine_t state")
        self.key = 0
        self.addr_hi = 0
        ra_core_engine_init(self._state, 0, 0)
        self._wire_bitgen()

    def __init__(self, key=None, addr_hi=0, *, seed=None):
        cdef uint32_t k32
        cdef uint32_t a32

        if seed is not None:
            if key is not None:
                raise TypeError("cannot specify both key and seed")
            key = seed

        if key is None or isinstance(key, (SeedSequence, ISeedSequence)):
            if addr_hi != 0:
                raise ValueError("cannot specify addr_hi when key is None or a SeedSequence")
            BitGenerator.__init__(self, key)
            words = self._seed_seq.generate_state(2, dtype=np.uint32)
            k32 = <uint32_t>int(words[0])
            a32 = <uint32_t>int(words[1])
        else:
            k32 = <uint32_t>(operator.index(key) & 0xFFFFFFFF)
            a32 = <uint32_t>(operator.index(addr_hi) & 0xFFFFFFFF)
            BitGenerator.__init__(self, [int(k32), int(a32)])

        with self.lock:
            self.key = k32
            self.addr_hi = a32
            ra_core_engine_init(self._state, k32, a32)
            self._wire_bitgen()

    def __dealloc__(self):
        if self._state != NULL:
            ra_core_engine_free(self._state)
            self._state = NULL

    @property
    def position(self):
        """Total 32-bit words this stream has emitted so far."""
        if self._state == NULL:
            return 0
        return ra_core_engine_position(self._state)

    def discard(self, uint64_t z):
        """Advance the stream by z 32-bit words without returning them."""
        with self.lock:
            ra_core_engine_discard(self._state, z)

    @property
    def state(self):
        cdef size_t size = ra_core_engine_struct_size()
        cdef bytearray buf = bytearray(size)
        cdef unsigned char[::1] view = buf
        with self.lock:
            ra_core_engine_save(self._state, <uint8_t *>&view[0])
        return {
            "bit_generator": self.__class__.__name__,
            "state": bytes(buf),
        }

    @state.setter
    def state(self, value):
        if not isinstance(value, dict):
            raise TypeError("state must be a dict")
        if value.get("bit_generator") != self.__class__.__name__:
            raise ValueError(
                f"state must be for {self.__class__.__name__}, "
                f"got {value.get('bit_generator')!r}"
            )
        raw = value.get("state")
        if not isinstance(raw, (bytes, bytearray)):
            raise TypeError("state['state'] must be bytes or bytearray")
        cdef size_t expected = ra_core_engine_struct_size()
        if <size_t>len(raw) != expected:
            raise ValueError(
                f"expected {expected} bytes of ra_core_engine_t state, got {len(raw)}"
            )
        cdef const unsigned char[::1] view = raw
        cdef int rc
        with self.lock:
            rc = ra_core_engine_load(self._state, <const uint8_t *>&view[0])
            if rc != 0:
                raise ValueError("corrupt or invalid RaCoreBitGenerator state")
            self.key = ra_core_engine_key(self._state)
            self.addr_hi = ra_core_engine_addr_hi(self._state)

    def __repr__(self):
        return (f"RaCoreBitGenerator(key=0x{self.key:08x}, "
                f"addr_hi=0x{self.addr_hi:08x}, position={self.position})")

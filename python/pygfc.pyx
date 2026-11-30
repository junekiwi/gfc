# distutils: sources = src/gfc.c
# distutils: include_dirs = include/
import sys

from libc.stdint cimport uint64_t


cdef extern from "gfc/gfc.h":
    cdef struct GFC:
        pass

    GFC* gfc_init(uint64_t range, uint64_t rounds, uint64_t seed)
    void gfc_destroy(GFC* gfc)
    uint64_t gfc_decrypt(const GFC* gfc, const uint64_t m)
    uint64_t gfc_encrypt(const GFC* gfc, const uint64_t m)


cdef class Permutation:
    cdef uint64_t range
    cdef uint64_t rounds
    cdef uint64_t seed
    cdef GFC* perm;

    def __init__(self, uint64_t range, uint64_t rounds, uint64_t seed):
        self.range = range
        self.rounds = rounds
        self.seed = seed
        self.perm = gfc_init(range, rounds, seed)

    def __dealloc__(self):
         gfc_destroy(self.perm)

    def __getstate__(self):
        return (self.range, self.rounds, self.seed)

    def __setstate__(self, state):
        self.__init__(*state)

    # The index is deliberately untyped: Cython converts typed integer indices
    # to Py_ssize_t, which cannot hold values above 2^63 - 1.
    def __getitem__(self, i):
        cdef uint64_t m = i
        if m >= self.range:
            raise IndexError
        return gfc_encrypt(self.perm, m)

    def __iter__(self):
        cdef uint64_t i = 0
        while i < self.range:
            yield gfc_encrypt(self.perm, i)
            i += 1

    def __bool__(self):
        return self.range != 0

    def __len__(self):
        # Same behavior as len(range(...)).
        if self.range > <uint64_t>sys.maxsize:
            raise OverflowError("range is too large for len()")
        return self.range

    cpdef uint64_t inv(self, uint64_t i):
        if i >= self.range:
            raise IndexError
        return gfc_decrypt(self.perm, i)

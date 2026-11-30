import pickle
import sys
from itertools import islice

import pytest

from pygfc import Permutation


def test_gfc():
    for range_ in [0, 1, 10, 2 ** 16]:
        for rounds in [0, 1, 6]:
            for seed in [0, 1, 42]:
                perm = Permutation(range_, rounds, seed)
                assert len(perm) == range_
                assert set(perm) == set(range(range_))
                for i in range(range_):
                    assert perm.inv(perm[i]) == i

    perm = Permutation(2 ** 16, 3, 42)
    assert all(perm[i] != i for i in range(range_))
    with pytest.raises(IndexError):
        perm[2 ** 16]


def test_known_answers():
    # Must match the C test vectors, see src/gfc_test.c.
    perm = Permutation(1000003, 6, 42)
    assert [perm[i] for i in range(4)] == [889943, 492907, 761116, 908715]
    perm = Permutation(2 ** 64 - 1, 6, 2021)
    assert perm[0] == 2877530710088213306
    assert perm.inv(2877530710088213306) == 0


def test_seeds():
    seeds = list(range(256)) + [i << 32 for i in range(1, 256)]
    perms = {tuple(Permutation(10 ** 12, 6, s)[i] for i in range(2)) for s in seeds}
    assert len(perms) == len(seeds)


@pytest.mark.parametrize(
    "range_", [2 ** 52 + 1, (2 ** 32 - 1) ** 2 + 1, 10 ** 19, 2 ** 64 - 1]
)
def test_large_ranges(range_):
    perm = Permutation(range_, 6, 1)
    for i in [*range(1000), *range(range_ - 1000, range_)]:
        assert perm.inv(perm[i]) == i


def test_ranges_above_ssize_t():
    perm = Permutation(2 ** 64 - 1, 6, 1)
    assert perm
    assert not Permutation(0, 6, 1)
    assert list(islice(perm, 3)) == [perm[0], perm[1], perm[2]]
    with pytest.raises(OverflowError):
        len(perm)
    assert len(Permutation(sys.maxsize, 6, 1)) == sys.maxsize


def test_pickle():
    perm1 = Permutation(2 ** 64 - 1, 6, 2021)
    perm2 = pickle.loads(pickle.dumps(perm1))
    for i in range(2048):
        assert perm1[i] == perm2[i]

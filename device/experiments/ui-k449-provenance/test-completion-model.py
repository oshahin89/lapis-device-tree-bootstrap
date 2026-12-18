#!/usr/bin/env python3
"""Host model of existing lg_done_seen decision; this is not a kernel patch."""
import ctypes


def after(a, b):
    return ctypes.c_int32(a - b).value > 0


def current_needs_clean(seq, done, cleaned):
    return after(seq, cleaned) or after(cleaned, done)


def main():
    assert current_needs_clean(2, 2, 1)
    assert not current_needs_clean(2, 2, 2)
    assert current_needs_clean(1, 1, 3)
    # The old implementation has no group-incarnation field. Equal sequence
    # values are indistinguishable across successive physical group lifetimes.
    old = (7, 2)
    new = (8, 2)
    assert old[0] != new[0]
    assert not current_needs_clean(new[1], new[1], old[1])
    # lg_l2_clean_locked returns void even on an unconfirmed IRQ; the caller
    # advances the sequence regardless. This models that observed source path.
    clean_confirmed = False
    done = 3
    cleaned = done
    assert not clean_confirmed and not current_needs_clean(done, done, cleaned)
    print("PASS source decision model: equal-sequence incarnation and unconfirmed-clean ambiguity reproduced")


if __name__ == "__main__":
    main()

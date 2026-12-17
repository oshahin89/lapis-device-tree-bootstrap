"""Reproduce dropped RT2 initialization using both real C decisions."""
from pathlib import Path
import re
import subprocess
import tempfile

here = Path(__file__).resolve().parent
patch = (here / "pass-load.patch").read_text().splitlines()
old = "\n".join(line[1:] for line in patch if line.startswith((" ", "-")))
new = "\n".join(line[1:] for line in patch if line.startswith((" ", "+")))

before = re.search(r"^static struct draw \*\npass_first_draw\(.*?^\}", old, re.M | re.S).group()
after = re.search(r"^static void\npass_apply_load_actions\(.*?^\}", new, re.M | re.S).group()
assert "pass_submit_load_actions(last_pass, o->draw," in new
assert "pass_apply_load_actions(d);" in new
source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
struct draw {
    const void *target, *more[7];
    unsigned levels[8], clear, dontcare_load;
    double clear_color[4], more_clear[7][4];
};
static bool keep;
static bool keep_all(void) { return keep; }
""" + before + "\n" + after + r"""
/* A tiny oracle for the mask input the path blit reads; this is not a GPU
 * simulation or a claim about hardware output. */
static double coverage(const struct draw *d, double old_rt2) {
    return d->clear & 4 ? d->more_clear[1][0] : old_rt2;
}
int main(void) {
    int primary, auxiliary, mask;
    struct draw prior = {.target=&primary, .more={&auxiliary, &mask}};
    struct draw next = prior;
    next.clear = 1;                /* explicit clear on primary, load on RT1 */
    next.clear_color[0] = 0.25;
    next.dontcare_load = 4;        /* RT2 is fresh, reused allocation */
    next.more_clear[1][0] = 0.625; /* descriptor color is irrelevant */
    const struct draw fresh = next;
    (void)pass_first_draw(&prior, &next);
    assert(coverage(&next, 0.75) == 0.75); /* old pass's mask gets fetched */
    assert(next.clear == 1);
    next = fresh;
    pass_apply_load_actions(&next);
    assert(coverage(&next, 0.75) == 0.0 && next.clear == 5);
    assert(next.clear_color[0] == 0.25); /* explicit primary clear preserved */

    /* Same encoder's later draw: load actions already spent, no new clear. */
    struct draw continuation = prior;
    pass_apply_load_actions(&continuation);
    assert(continuation.clear == 0 && coverage(&continuation, 0.75) == 0.75);

    /* Explicit RT2 Clear and ordinary first pass still behave as before. */
    struct draw explicit = prior;
    explicit.clear = 4;
    explicit.more_clear[1][0] = 0.375;
    pass_apply_load_actions(&explicit);
    assert(coverage(&explicit, 0.75) == 0.375);
    struct draw old_first = fresh, new_first = fresh;
    (void)pass_first_draw(NULL, &old_first);
    pass_apply_load_actions(&new_first);
    assert(old_first.clear == new_first.clear);
    assert(coverage(&old_first, 0.75) == coverage(&new_first, 0.75));

    keep = true;
    next = fresh;
    pass_apply_load_actions(&next);
    assert(next.clear == 1 && coverage(&next, 0.75) == 0.75);
    puts("PASS: adjacent encoders sharing RT2 no longer reuse previous coverage; continuation and explicit clears unchanged");
}
"""
with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    (p / "test.c").write_text(source)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(p / "test.c"),
                    "-o", str(p / "test")], check=True)
    subprocess.run([str(p / "test")], check=True)

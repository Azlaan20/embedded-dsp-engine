# Second protocol, version 1.0.1

The [first held-out run](PROTOCOL.md) met 21 of 21 limits. After it, the check for undefined behaviour in the CI found a defect in the frozen code. Rule 2 of the first protocol asks for a new freeze and new seeds, so there is a second run.

**Changed in the engine**
- `edsp_filter.cpp`: the fixed-point filter shifted a negative number to the left, which C++11 does not define. It is now a multiplication. All compilers used here gave the right bits before, too.
- Constants such as `Stream::kBuffer` are now an `enum`, so that a C++11 program may use them by reference. Before, this did not link.

**Changed in the test:** the 20 persons are chosen from those who were not in the first run. All seeds come from the hash of the new freeze commit.

**Not changed:** the 21 limits, the comparison filters, the way of scoring and all other rules. The first result stays in [results/heldout_1.json](../results/heldout_1.json), the second goes to `results/heldout_2.json`.

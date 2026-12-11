# Vendored `fixed`

A **generated copy** of [mas-bandwidth/fixed](https://github.com/mas-bandwidth/fixed), the
deterministic fixed-point library that moo's `number` is built on (docs/DESIGN.md,
"Semantics").

    Pinned at: unreleased-ae8f2fb  (ae8f2fb41921fa08d86d86ff6a7f6051243d3ed3)

fixed main after #74: `fixISqrt128High` seeds from an integer estimate, so `FIX_SQRT_SEED`, fixed's last
floating point, is gone, and every square root, length and normalize is bit-identical to the previous pin.
Since the previous pin (v1.5.0, 8dda4fc) fixed also made wide and time follow `fixed_t`'s overflow rule (#68),
added `fixed_turn.h` (#72) and made `FIX( x )` take only compile-time constants (#73). This is the commit
fixed3d vendors (fixed3d #122), so a moo program and fixed3d's sim compute with the same C, bit for bit. moo compiles it with `FIX_SATURATE` (CMake target `Moo.Fixed`).

## Do not edit anything in this directory

Every file here except this one is written by `tools/revendor-fixed.sh`. CI runs
`tools/revendor-fixed.sh --check` on every push and fails on any drift, and checks that the
pin line above matches the script. To change this code, change it upstream in
`mas-bandwidth/fixed`, then move the pin in the script and here, in one commit, together with
fixed3d.

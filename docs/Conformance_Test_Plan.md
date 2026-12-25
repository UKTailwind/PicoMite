# Conformance testing: where the plan is

10 December 2026.

The plan for one conformance suite shared by the PicoMite and the Colour Maximite 2 is kept in one place, in the
CMM2's tree:

    D:\Dropbox\VSCode-STM32\CMM2V1.5\docs\Conformance_Test_Plan.md

It covers both firmwares: the eight test stations and the build each runs, the shared suite and its runner, the
static check of all 20 PicoMite builds' commands, the loader's test program (`svctest`), what is not machine-tested,
and the phases. The parts that change this tree are the build step that writes each build's surface file, the port of
the CMM2's `tools/manual/inventory.py`, the services' layout check, the exit code readable from BASIC, the raise of
`PMIMG_API_VERSION`, and the check in `tools/release_preflight.py` for a green conformance run.

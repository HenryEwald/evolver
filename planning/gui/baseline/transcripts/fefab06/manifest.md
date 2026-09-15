# Baseline capture manifest

- Source commit: `fefab06e250a6cf7f359af7e47152dabb0f53368`
- Platform: Ubuntu 24.04 WSL2, `x86_64-linux-gnu`
- Compiler: GCC 13.3.0
- Precision/IDs: default `REAL=double`, default 32-bit element IDs
- Optional METIS: absent
- Threads: `-p1`
- Executable: `../../bin/fefab06-wsl-x86_64/evolver`
- Executable SHA-256:
  `e1b1e1cb4c6fbe9c67b884689e164414b9630366c5bbafa8ec4f8ef6070814d4`
- Environment: `EVOLVERPATH=$PWD/fe:$PWD/doc`
- Invocation: `evolver -p1 -x -f <fixture.cmd> <model.fe>`

Each fixture has two raw stdout/stderr pairs. Exit status was 0 in both runs for
`cube`, `mound`, `knotty`, `twointor`, `quad`, and `100grain`; `simplex3` exited
139 in both runs after its load/count capture. Successful repeated numerical
output was exact at printed precision.

| Fixture | Model SHA-256 | Command SHA-256 |
| --- | --- | --- |
| cube | `38be679f33a49c4a28eae0ab71e7e4c8a48c8da85daa0e6cf6bfa40ef78d06c8` | `d6a27d850a78887cb48306e57053162789bf6c1f5662e1411907c0d271ad645c` |
| mound | `fc2cafb66be76af713b4c19675daa9ca53edd02ca5a270507528fb5a249ef869` | `100d7144cdc94e56c4f696c0ac99810279e6fad7498445111fd93057316c46a9` |
| knotty | `62f46731259dcd8eb9053b9daeb6de7e8f1db0406e0caa3b7948975fabe5546d` | `34fa336fddd87410f72859c8c32a6ba8a1479ccf890575b8c9ebae93f0df23b3` |
| twointor | `47c50c68889eeb344f84a710c1691d7dcfb38e20c3d2f51f06f598293fd518fd` | `fa4568ca81ffd50b47502e5e6fe5f75a6a54125c58f6641eb9706ee22add7caf` |
| quad | `dd904467cf88b74452862f914386586c7946ba1b0d94e791e367711313cdc1f9` | `2e2f821f1944a92fd8f21df9995e123bc8badc30fbdd76149b0345a44f58e8af` |
| simplex3 | `4ab6f163102ea88867f8ba01e1917b63b6317bc8528f7d0d1e0575443c269d9e` | `4708c079c8305928383cd781ea57f725aaf0b329d08daacd671609075818f1d0` |
| 100grain | `939cb8c3b8f8451f1f07b0c6673f6ab82148814327f534120b758b322ad46170` | `239d057151553a8edb27df72813c97690b5e93e3182e6ea78aef6bea2ce3e063` |

# PT2 ring V18–V24 receipts

2026-10-15. These identify the failed/diagnostic inputs; they do not accept Phase A.

## Process receipts

| Run | Exit | Timeout | Seconds | Numbered warnings/errors | Zero-area warning lines |
|---|---:|---|---:|---|---:|
| prepare-syntax | 2408 | false | 0.024 | {} | 0 |
| load | 0 | false | 0.037 | {} | 0 |
| prepare | 0 | false | 39.558 | {} | 0 |
| settle | 0 | false | 4.344 | {} | 0 |
| bond | 0 | false | 47.143 | {} | 40 |
| v19-bond | 0 | false | 79.592 | {} | 2770 |
| v20-bond | 0 | false | 53.938 | {} | 598 |
| v21-stability | 1606 | false | 0.106 | {"1606":1} | 0 |
| v22-stability | 0 | false | 0.946 | {} | 0 |
| v23-saddle | 0 | false | 0.604 | {} | 0 |
| v23-refine | 0 | false | 6.867 | {} | 0 |
| v24-minus0p02 | 0 | false | 0.412 | {} | 0 |
| v24-minus0p01 | 0 | false | 0.42 | {} | 0 |
| v24-0p01 | 0 | false | 0.399 | {} | 0 |
| v24-0p02 | 0 | false | 0.402 | {} | 0 |

## SHA256

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` | `4012d514b140387a24bd6b47f639dbf9feba8dcdfc05569f28df0269a2c31ff6` |
| `build-native/bin/evolver.exe` | `d3bf83c3de7bbae20b6cc3e5ce936c965c06c9a3543c000d49c84fb62a71d969` |
| `planning/fluid/validation/PT2-ring-audit.cjs` | `ae0c5dc00bea30b6a8ebd362d6baa093003bc12fb12b0398d3f6d2b930832628` |
| `planning/fluid/validation/PT2-ring-run.cjs` | `4109ea38838d448945f8d84c7b4c83d501b68dbb43ac99483d0c438004c0ab96` |
| `planning/fluid/validation/PT2-ring-phaseA-V18-bond.cmd` | `fa801828394d9e54536ae14f8eab878da04474417e92cab7e5e617695ca85a8f` |
| `planning/fluid/validation/PT2-ring-phaseA-V18-prepare.cmd` | `1986a68152d75228bfdbe0cb87dda71227e3156164b067f591c1a81dd0ef76a8` |
| `planning/fluid/validation/PT2-ring-phaseA-V18-settings.md` | `e8012fc991a3df8b5663881b44082bac3ccaa0b73390dbebc4bea49adec27177` |
| `planning/fluid/validation/PT2-ring-phaseA-V18-settle.cmd` | `0d2405e3e78ccb1506e6582590f003f870fcb94db8716d0bf2946965ee61a0de` |
| `planning/fluid/validation/PT2-ring-phaseA-V19-bond.cmd` | `f9edf9c106dcc091bbeae64f4b49835d3e5e56c8eb77f7ea83643ab82f7f24db` |
| `planning/fluid/validation/PT2-ring-phaseA-V19-settings.md` | `0197b04fb9d1f4856e5e0273a01298606b1c80a1e4f6981e65f0b8f849ed74ab` |
| `planning/fluid/validation/PT2-ring-phaseA-V20-bond.cmd` | `996fd887d7c40458088cdadc5e8f68b7a2fe64e5ab07a04a82a982e054991f79` |
| `planning/fluid/validation/PT2-ring-phaseA-V20-settings.md` | `c91ba58506517921467c6b3b7de3459122d7952cf9045ded61be21c7f43518f1` |
| `planning/fluid/validation/PT2-ring-phaseA-V21-settings.md` | `5e2cd5f154ebb5238edc7b270527dcc4b481bf308bce0184e528f832df6bc6d4` |
| `planning/fluid/validation/PT2-ring-phaseA-V21-stability.cmd` | `cf4064a9e4ed1a3f2f36430d0d6b19575eaee425e23b21834b7206ac5614af1d` |
| `planning/fluid/validation/PT2-ring-phaseA-V22-settings.md` | `62dea3664059284881f1a1c88e5f031ee758ac0941e0b55a594aaff5f8fe594f` |
| `planning/fluid/validation/PT2-ring-phaseA-V22-stability.cmd` | `9dc6c2dbee450cbde036758d45fbaeffddc521fb138cee91b35b6c098cddc30b` |
| `planning/fluid/validation/PT2-ring-phaseA-V23-refine.cmd` | `c831cbd0186d8d70e0ed9a57b47e69fc5cf4b141a9b72e644ecebe695ecf9f7c` |
| `planning/fluid/validation/PT2-ring-phaseA-V23-saddle.cmd` | `d8aa8cef9f6392c20f0d12fc8a54d5d066441f724a39398ecebc8596a538f4b6` |
| `planning/fluid/validation/PT2-ring-phaseA-V23-settings.md` | `b6f0995461c11d0ff1b8efbd3dd092e789b35527ad38d3445edfcb24c16d11ee` |
| `planning/fluid/validation/PT2-ring-phaseA-V24-0p01.cmd` | `14070016f313ea2412c0113048b65a2e24e0279b8807fa6d056534739145d6dd` |
| `planning/fluid/validation/PT2-ring-phaseA-V24-0p02.cmd` | `06ce7ca5659c4102251c0085add595788a3ae4ce128ec7e36c893c24f3e9c4e6` |
| `planning/fluid/validation/PT2-ring-phaseA-V24-minus0p01.cmd` | `a4627ef7e86dcf3aa89f5e0aeb268ff5dfb54f4b2a7ad77f3f7eaa6352a8d621` |
| `planning/fluid/validation/PT2-ring-phaseA-V24-minus0p02.cmd` | `790b18b05c2c6e527661285b49625117d0902742975351d4650da22f715845b2` |
| `planning/fluid/validation/PT2-ring-phaseA-V24-settings.md` | `84ffef126d44172af2b36204388a4642b0bc038f0cca5d4e387b01cfb7a7cc4a` |
| `.sdd/tank/phaseA-v18/load.dmp` | `717c708a612e57a6d9a94a9ff17e224611c7dca83ca3c42c7b217c52036e4960` |
| `.sdd/tank/phaseA-v18/prepare.dmp` | `ff0014a9796f68ba23ad31bb3bfe02755f95f4b496e46aaeb75c6500fac86154` |
| `.sdd/tank/phaseA-v18/settle.dmp` | `2545cfc222977cb3ebe06988b2346b40ed767cf5e40494659fcdf41321bfddc6` |
| `.sdd/tank/phaseA-v18/bond.dmp` | `4b4c89a849cb18f01d399f1b0d5be20a8cc1a38be6175338a16c125c62c6fb25` |
| `.sdd/tank/phaseA-v18/v19-bond.dmp` | `e92081b9d14ae7f5936b9ed5f13308c29141f57fb151d84237855f5091da9139` |
| `.sdd/tank/phaseA-v18/v20-bond.dmp` | `886b92f1150ed21c2c1ff5cdf8f568cb8fd4da195b365a319584e3b6442f611f` |
| `.sdd/tank/phaseA-v18/v22-stability.dmp` | `8ee81adadfadd5eea05bf712ae9b57ae274dfbafc465ab5c6053db9fea1b29a7` |
| `.sdd/tank/phaseA-v18/v23-saddle.dmp` | `c639211186aa4ab5d40578e583b72feaeceb8d12805cbb3310209b5672c1caf2` |
| `.sdd/tank/phaseA-v18/v23-refine.dmp` | `071acb166d2a81089b50cc9982541e307a7e94cb3f065b56e38c27e43d35fee6` |
| `.sdd/tank/phaseA-v18/v24-minus0p02.dmp` | `e459038f86aa298f281b311171199ca5f76d2227506714213904ed78d389269c` |
| `.sdd/tank/phaseA-v18/v24-minus0p01.dmp` | `4d6ed5623667ad62e3b2c985280fe2fafc8c1ac05e40fbbd9e653e5248b13f20` |
| `.sdd/tank/phaseA-v18/v24-0p01.dmp` | `d81425012627afc3f9b104abcc185d54f0b5c05afd6fa4bcb9755c27db15a5b9` |
| `.sdd/tank/phaseA-v18/v24-0p02.dmp` | `439ef538587a7bbd7dd4fcaa0bd57c55ecd883c0106f93f4e9dfedfc119d7d56` |

Checks: native CLI smoke PASS (6 -> 4.90465376266204); independent audit13 snapshots (12 topology passes,10 topology plus quality passes); five damaged fixtures rejected; both Node syntax checks PASS; all13 new tracked Evolver command files end q/q. Raw histories are local; full sweeps and GUI validation NOT RUN.

Final file checks:28 changed/new planning files have no trailing whitespace;
all13 command endings pass; all11 relative links in the new Markdown files
resolve; git diff --check passes. No native executable or hand model was edited.
